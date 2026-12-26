#include "solid_tool.h"

#include <QFuture>
#include <QPromise>
#include <QThreadPool>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "core/document/arrange.h"

namespace mulciber {

SolidTool::SolidTool(QObject* parent) : QObject(parent) {
  constexpr int kProgressIntervalMs = 200;
  progress_timer_.setInterval(kProgressIntervalMs);
  connect(&progress_timer_, &QTimer::timeout, this, &SolidTool::ShowProgress);
}

SolidTool::~SolidTool() {
  if (running_) {
    running_->Cancel();
  }
}

void SolidTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  cancel();
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &SolidTool::cancel);
    connect(document_, &DocumentModel::selectionChanged, this, &SolidTool::cancel);
  }
  emit documentChanged();
}

void SolidTool::Start(Mode mode) {
  if (!document_ || mode == Mode::kNone) {
    return;
  }
  const std::vector<InstanceId>& selected = document_->selection_order();
  const std::optional<Bounds>& bounds = document_->selection_bounds();
  if (selected.size() < (mode == Mode::kSplit ? 1U : 2U) || !bounds) {
    return;
  }
  StopWork();
  if (mode_ == Mode::kNone) {
    // When going from one to another, a swap stays.
    objects_ = selected;
  }
  mode_ = mode;
  if (mode == Mode::kSplit) {
    const Scene& scene = *document_->scene();
    const auto object = std::ranges::find(scene.objects, objects_.front().object, &Object::id);
    plane_corner_ = scene.PlateOrigin(object->instances.at(objects_.front().index).plate);
    selection_bounds_ = *bounds;
    plane_point_ = bounds->center();
    lean_back_ = 0;
    lean_right_ = 0;
  }
  result_.reset();
  preview_.reset();
  problem_.clear();
  emit modeChanged();
  emit previewChanged();
  RequestChanged(false);
}

void SolidTool::cancel() {
  if (mode_ == Mode::kNone) {
    return;
  }
  StopWork();
  mode_ = Mode::kNone;
  objects_.clear();
  result_.reset();
  preview_.reset();
  problem_.clear();
  emit modeChanged();
  emit requestChanged();
  emit stateChanged();
  emit previewChanged();
}

void SolidTool::apply() {
  if (!canApply() || !document_) {
    return;
  }
  const Result result = result_;
  const QString name = mode_ == Mode::kMerge       ? tr("Merge")
                       : mode_ == Mode::kSubtract  ? tr("Subtract")
                       : mode_ == Mode::kIntersect ? tr("Intersect")
                                                   : tr("Split");
  cancel();
  const auto& changed = std::get<CombineResult>(*result);
  document_->Apply(name, changed.scene, changed.changed);
}

void SolidTool::swap() {
  if (objects_.size() > 1) {
    std::ranges::rotate(objects_, objects_.begin() + 1);
    RequestChanged(false);
  }
}

void SolidTool::setKeepsOthers(bool value) {
  if (value != keeps_others_) {
    keeps_others_ = value;
    RequestChanged(false);
  }
}

void SolidTool::setKeptSide(int side) {
  const auto chosen = static_cast<KeptSide>(std::clamp(side, 0, 2));
  if (chosen != kept_side_) {
    kept_side_ = chosen;
    RequestChanged(false);
  }
}

Matrix4 SolidTool::plane_frame() const {
  return Matrix4::Translation(plane_point_) * RotationAround(Axis::kY, lean_right_, {}) *
         RotationAround(Axis::kX, -lean_back_, {});
}

void SolidTool::SetPlaneFrame(const Matrix4& frame) {
  constexpr double kDegreesPerRadian = 180 / std::numbers::pi;
  const Vec3d arrow = Normalized(frame.TransformVector({0, 0, 1}));
  plane_point_ = frame.TransformPoint({});
  lean_back_ = std::asin(std::clamp(arrow.y, -1.0, 1.0)) * kDegreesPerRadian;
  // Leaning fully to the back or the front, it doesn't lean to a side.
  lean_right_ =
      std::hypot(arrow.x, arrow.z) > 1e-9 ? std::atan2(arrow.x, arrow.z) * kDegreesPerRadian : 0;
  RequestChanged(true);
}

double SolidTool::planePosition() const {
  return Dot(plane_frame().TransformVector({0, 0, 1}), plane_point_ - plane_corner_);
}

void SolidTool::setPlanePosition(double millimeters) {
  const double change = millimeters - planePosition();
  if (std::isfinite(change) && change != 0) {
    plane_point_ = plane_point_ + plane_frame().TransformVector({0, 0, 1}) * change;
    RequestChanged(true);
  }
}

void SolidTool::setLeanBack(double degrees) {
  if (std::isfinite(degrees) && degrees != lean_back_) {
    lean_back_ = std::clamp(degrees, -90.0, 90.0);
    RequestChanged(true);
  }
}

void SolidTool::setLeanRight(double degrees) {
  if (std::isfinite(degrees) && degrees != lean_right_) {
    lean_right_ = std::remainder(degrees, 360.0);
    RequestChanged(true);
  }
}

std::vector<Vec3d> SolidTool::PlaneOutline() const {
  const Matrix4 frame = plane_frame();
  const Vec3d arrow = frame.TransformVector({0, 0, 1});
  const Vec3d center = selection_bounds_.center();
  const Vec3d middle = center + arrow * Dot(arrow, plane_point_ - center);
  // Goes around what is cut, whatever the angle.
  const double reach = Length(selection_bounds_.size()) * 0.55;
  std::vector<Vec3d> corners;
  for (const auto& [x, y] :
       {std::pair(-1, -1), std::pair(1, -1), std::pair(1, 1), std::pair(-1, 1)}) {
    corners.push_back(middle + frame.TransformVector({x * reach, y * reach, 0}));
  }
  return corners;
}

void SolidTool::RequestChanged(bool may_wait) {
  emit requestChanged();
  if (running_ && may_wait) {
    is_outdated_ = true;
    return;
  }
  StopWork();
  if (is_active() && document_) {
    StartWork();
  }
}

void SolidTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
  is_outdated_ = false;
  progress_timer_.stop();
  if (progress_ != -1) {
    progress_ = -1;
    emit progressChanged();
  }
}

void SolidTool::StartWork() {
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  progress_timer_.start();

  auto promise = std::make_shared<QPromise<Result>>();
  promise->future().then(this, [this, work](const Result& result) { Receive(work, result); });
  promise->start();
  const ScenePtr scene = document_->scene();
  const auto run = [promise](auto calculate) {
    QThreadPool::globalInstance()->start([promise, calculate = std::move(calculate)] {
      promise->addResult(
          std::make_shared<const std::variant<CombineResult, CombineError>>(calculate()));
      promise->finish();
    });
  };
  if (mode_ == Mode::kSplit) {
    SplitRequest request{.objects = {objects_.begin(), objects_.end()},
                         .point = plane_point_,
                         .normal = plane_frame().TransformVector({0, 0, 1}),
                         .kept = kept_side_,
                         .new_ids = {}};
    for (std::size_t i = 0; i < objects_.size() * 2; ++i) {
      request.new_ids.push_back(document_->NewObjectId());
    }
    run([scene, work, request] { return SplitObjects(*scene, request, *work); });
  } else {
    const CombineRequest request{.operation = static_cast<BooleanOperation>(mode_),
                                 .base = objects_.front(),
                                 .others = {objects_.begin() + 1, objects_.end()},
                                 .keeps_others = keeps_others_,
                                 .new_id = document_->NewObjectId()};
    run([scene, work, request] { return CombineObjects(*scene, request, *work); });
  }
  emit stateChanged();
}

void SolidTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work != running_) {
    return;
  }
  const bool is_outdated = is_outdated_;
  StopWork();
  result_.reset();
  preview_.reset();
  problem_.clear();
  if (const auto* error = std::get_if<CombineError>(result.get())) {
    problem_ = Describe(*error);
  } else {
    result_ = result;
    // Shares the ownership.
    preview_ = ScenePtr(result, &std::get<CombineResult>(*result).scene);
  }
  if (is_outdated) {
    StartWork();
  }
  emit stateChanged();
  emit previewChanged();
}

void SolidTool::ShowProgress() {
  if (running_) {
    progress_ = running_->fraction();
    emit progressChanged();
  }
}

ScenePtr SolidTool::preview() const { return preview_; }

QString SolidTool::NameOf(ObjectId id) const {
  if (document_) {
    const auto& objects = document_->scene()->objects;
    const auto object = std::ranges::find(objects, id, &Object::id);
    if (object != objects.end()) {
      return QString::fromStdString(object->name);
    }
  }
  return {};
}

QString SolidTool::baseName() const {
  return objects_.empty() ? QString() : NameOf(objects_.front().object);
}

QStringList SolidTool::otherNames() const {
  QStringList result;
  for (std::size_t i = 1; i < objects_.size(); ++i) {
    result.append(NameOf(objects_[i].object));
  }
  return result;
}

bool SolidTool::losesPainting() const {
  return document_ &&
         std::ranges::any_of(document_->scene()->objects, [this](const Object& object) {
           return std::ranges::find(objects_, object.id, &InstanceId::object) != objects_.end() &&
                  std::ranges::any_of(object.parts,
                                      [](const Part& part) { return part.surface != nullptr; });
         });
}

std::vector<Bounds> SolidTool::BoundsOf(const std::vector<InstanceId>& ids) const {
  std::vector<Bounds> result;
  if (!document_) {
    return result;
  }
  for (const InstanceId& id : ids) {
    if (const auto bounds = document_->scene()->WorldBounds(Selection{id})) {
      result.push_back(*bounds);
    }
  }
  return result;
}

std::vector<Bounds> SolidTool::BaseBounds() const {
  // Splitting treats all alike.
  return mode_ == Mode::kSplit || objects_.empty() ? BoundsOf(objects_)
                                                   : BoundsOf({objects_.front()});
}

std::vector<Bounds> SolidTool::OtherBounds() const {
  return mode_ == Mode::kSplit || objects_.empty()
             ? std::vector<Bounds>()
             : BoundsOf({objects_.begin() + 1, objects_.end()});
}

QString SolidTool::Describe(const CombineError& error) const {
  using Kind = CombineError::Kind;
  switch (error.kind) {
    case Kind::kNotSolid:
      return tr("“%1” is not a solid, so it can't be used. Select it alone to see its faults.")
          .arg(NameOf(error.object.value_or(ObjectId{})));
    case Kind::kNothingLeft:
      return mode_ == Mode::kSubtract
                 ? tr("Nothing would be left of “%1”. Try to swap the objects.").arg(baseName())
                 : tr("The objects have no space in common, so nothing would be left.");
    case Kind::kNoContact:
      return mode_ == Mode::kSplit
                 ? tr("The plane doesn't go through anything that is selected. Move it.")
                 : tr("The other objects don't touch “%1”, so nothing would change.")
                       .arg(baseName());
    case Kind::kTooLarge:
      return tr("The result would have too many triangles.");
    case Kind::kFailed:
      return tr("This didn't work. There may not be enough memory. Try it with fewer objects.");
    case Kind::kCanceled:
      break;
  }
  return {};
}

}  // namespace mulciber
