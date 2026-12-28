#include "solid_tool.h"

#include <QFuture>
#include <QPromise>
#include <QThreadPool>
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "user_settings.h"

namespace mulciber {

SolidTool::SolidTool(QObject* parent) : QObject(parent) {
  constexpr int kProgressIntervalMs = 200;
  progress_timer_.setInterval(kProgressIntervalMs);
  connect(&progress_timer_, &QTimer::timeout, this, &SolidTool::ShowProgress);
  painting_ = UserSettings::Instance().settings().cutting;
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &SolidTool::UseSettings);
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
    connect(document_, &DocumentModel::originChanged, this, &SolidTool::cancel);
  }
  emit documentChanged();
}

void SolidTool::Start(Mode mode) {
  if (!document_ || mode == Mode::kNone) {
    return;
  }
  const std::vector<InstanceId>& selected = document_->selection_order();
  const std::optional<Bounds>& bounds = document_->selection_bounds();
  const bool is_for_one = mode == Mode::kSplit || mode == Mode::kCutHoles;
  if (selected.size() < (is_for_one ? 1U : 2U) || !bounds ||
      (mode == Mode::kCutHoles && !document_->hasHoles())) {
    return;
  }
  StopWork();
  if (mode_ == Mode::kNone) {
    // When going from one to another, a swap stays.
    objects_ = selected;
  }
  mode_ = mode;
  hole_.reset();
  if (document_->selectedPartRole() == static_cast<int>(PartRole::kNegative)) {
    hole_ = document_->selected_part();
  }
  if (mode == Mode::kSplit) {
    const Scene& scene = *document_->scene();
    const auto object = std::ranges::find(scene.objects, objects_.front().object, &Object::id);
    plane_corner_ = document_->ZeroOf(object->instances.at(objects_.front().index).plate);
    selection_bounds_ = *bounds;
    plane_ = {.point = bounds->center()};
    pull_apart_ = 0;
    emit pullApartChanged();
  }
  ForgetResult();
  emit modeChanged();
  emit previewChanged();
  RequestChanged(false);
}

void SolidTool::ForgetResult() {
  result_.reset();
  preview_.reset();
  problem_.clear();
  note_.clear();
  edges_ = {};
  broken_object_.reset();
}

void SolidTool::cancel() {
  if (mode_ == Mode::kNone) {
    return;
  }
  StopWork();
  mode_ = Mode::kNone;
  objects_.clear();
  split_view_.reset();
  ForgetResult();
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
                       : mode_ == Mode::kCutHoles  ? tr("Cut Holes")
                       : mode_ == Mode::kJoin      ? tr("Join")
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

void SolidTool::setMakesHoles(bool value) {
  if (value != makes_holes_) {
    makes_holes_ = value;
    RequestChanged(false);
  }
}

void SolidTool::setLargestGap(double millimeters) {
  if (std::isfinite(millimeters) && millimeters != largest_gap_) {
    largest_gap_ = std::max(millimeters, 0.0);
    RequestChanged(false);
  }
}

void SolidTool::setLargestMove(double millimeters) {
  if (std::isfinite(millimeters) && millimeters != largest_move_) {
    largest_move_ = std::max(millimeters, 0.0);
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

void SolidTool::SetPlaneFrame(const Matrix4& frame) {
  plane_.SetFrame(frame);
  RequestChanged(true);
}

double SolidTool::planePosition() const {
  return Dot(plane_.Arrow(), plane_.point - plane_corner_);
}

void SolidTool::setPlanePosition(double millimeters) {
  const double change = millimeters - planePosition();
  if (std::isfinite(change) && change != 0) {
    plane_.point = plane_.point + plane_.Arrow() * change;
    RequestChanged(true);
  }
}

void SolidTool::setLeanBack(double degrees) {
  if (std::isfinite(degrees) && degrees != plane_.lean_back) {
    plane_.lean_back = std::clamp(degrees, -90.0, 90.0);
    RequestChanged(true);
  }
}

void SolidTool::setLeanRight(double degrees) {
  if (std::isfinite(degrees) && degrees != plane_.lean_right) {
    plane_.lean_right = std::remainder(degrees, 360.0);
    RequestChanged(true);
  }
}

void SolidTool::setPullApart(double part) {
  if (std::isfinite(part) && part != pull_apart_) {
    pull_apart_ = std::clamp(part, 0.0, 1.0);
    emit pullApartChanged();
  }
}

double SolidTool::SplitGap() const {
  if (mode_ != Mode::kSplit || kept_side_ != KeptSide::kBoth) {
    return 0;
  }
  const Vec3d arrow = plane_.Arrow();
  const Vec3d size = selection_bounds_.size();
  return pull_apart_ *
         (std::abs(arrow.x) * size.x + std::abs(arrow.y) * size.y + std::abs(arrow.z) * size.z);
}

void SolidTool::UpdateSplitView() {
  split_view_ = mode_ == Mode::kSplit && document_
                    ? std::make_shared<const SplitView>(
                          FindSplit(*document_->scene(), {objects_.begin(), objects_.end()},
                                    plane_.point, plane_.Arrow()))
                    : nullptr;
}

std::vector<Vec3d> SolidTool::PlaneOutline() const {
  const std::array<Vec3d, 4> corners = plane_.OutlineAround(selection_bounds_);
  return {corners.begin(), corners.end()};
}

void SolidTool::RequestChanged(bool may_wait) {
  UpdateSplitView();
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
                         .point = plane_.point,
                         .normal = plane_.Arrow(),
                         .kept = kept_side_,
                         .new_ids = {},
                         .painting = painting()};
    for (std::size_t i = 0; i < objects_.size() * 2; ++i) {
      request.new_ids.push_back(document_->NewObjectId());
    }
    run([scene, work, request] { return SplitObjects(*scene, request, *work); });
  } else if (mode_ == Mode::kCutHoles) {
    CutHolesRequest request{.objects = {}, .part = hole_, .painting = painting()};
    for (const InstanceId& id : objects_) {
      request.objects.push_back(id.object);
    }
    run([scene, work, request] { return CutHoles(*scene, request, *work); });
  } else if (mode_ == Mode::kJoin) {
    const JoinRequest request{.base = objects_.front(),
                              .others = {objects_.begin() + 1, objects_.end()},
                              .largest_gap = largest_gap_,
                              .largest_move = largest_move_,
                              .new_id = document_->NewObjectId(),
                              .painting = painting()};
    run([scene, work, request] { return JoinObjects(*scene, request, *work); });
  } else {
    const CombineRequest request{.operation = static_cast<BooleanOperation>(mode_),
                                 .base = objects_.front(),
                                 .others = {objects_.begin() + 1, objects_.end()},
                                 .keeps_others = keeps_others_,
                                 .new_id = document_->NewObjectId(),
                                 .makes_holes = makes_holes_,
                                 .painting = painting()};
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
  ForgetResult();
  if (const auto* error = std::get_if<CombineError>(result.get())) {
    edges_ = error->edges;
    problem_ = Describe(*error);
    if (error->kind == CombineError::Kind::kNotSolid) {
      broken_object_ = error->object;
    }
  } else {
    result_ = result;
    if (mode_ == Mode::kJoin) {
      const JoinReport& report = std::get<CombineResult>(*result).join;
      edges_ = report.edges;
      note_ = Describe(report);
    }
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

void SolidTool::UseSettings() {
  const CuttingSettings& now = UserSettings::Instance().settings().cutting;
  if (now != painting_) {
    painting_ = now;
    RequestChanged(false);
  }
}

void SolidTool::setKeepsPainting(bool value) {
  CuttingSettings changed = painting_;
  changed.keeps_painting = value;
  UserSettings::Instance().SetCutting(changed);
}

bool SolidTool::choosesPainting() const {
  if (!document_ || !is_active() || (mode_ == Mode::kSubtract && makes_holes_)) {
    return false;
  }
  if (!surfaceChoices().isEmpty()) {
    return true;
  }
  const Part* first = nullptr;
  for (const InstanceId& id : objects_) {
    const auto& objects = document_->scene()->objects;
    const auto object = std::ranges::find(objects, id.object, &Object::id);
    if (object == objects.end()) {
      continue;
    }
    for (const Part& part : object->parts) {
      if (part.surface || (part.file_data && part.file_data->attributes)) {
        return true;
      }
      if (part.role != PartRole::kNormal) {
        continue;
      }
      first = first != nullptr ? first : &part;
      if ((mode_ == Mode::kMerge || mode_ == Mode::kJoin) &&
          (part.filament != first->filament || part.color != first->color)) {
        return true;
      }
    }
  }
  return false;
}

QList<SurfaceChoice> SolidTool::surfaceChoices() const {
  QList<SurfaceChoice> result;
  if (!document_ || !is_active() || mode_ == Mode::kMerge || mode_ == Mode::kJoin ||
      (mode_ == Mode::kSubtract && makes_holes_)) {
    return result;
  }
  const auto add = [&](const QString& name, const QColor& color, CutSurfaces surfaces,
                       int filament) {
    SurfaceChoice choice;
    choice.name = name;
    choice.color = color;
    choice.setting = {.keeps_painting = true, .surfaces = surfaces, .filament = {filament}};
    result.append(choice);
  };
  const int remembered = painting_.filament.number;
  add(tr("As the object"), Qt::transparent, CutSurfaces::kObject, remembered);
  if (mode_ != Mode::kSplit) {
    add(mode_ == Mode::kCutHoles    ? tr("As the hole")
        : mode_ == Mode::kIntersect ? tr("As the other object")
                                    : tr("As the cutter"),
        Qt::transparent, CutSurfaces::kCutter, remembered);
  }
  int number = 0;
  for (const Color& color : document_->scene()->filaments) {
    ++number;
    add(tr("Filament %1").arg(number), QColor(color.red, color.green, color.blue),
        CutSurfaces::kFilament, number);
  }
  if (result.size() == 1) {
    result.clear();
  }
  return result;
}

int SolidTool::surfaceChoice() const {
  const QList<SurfaceChoice> choices = surfaceChoices();
  for (int i = 0; i < choices.size(); ++i) {
    const CuttingSettings& setting = choices[i].setting;
    if (setting.surfaces == painting_.surfaces && setting.filament == painting_.filament) {
      return i;
    }
  }
  return 0;
}

void SolidTool::setSurfaceChoice(int index) {
  const QList<SurfaceChoice> choices = surfaceChoices();
  if (index >= 0 && index < choices.size()) {
    UserSettings::Instance().SetCutting(choices[index].setting);
  }
}

PaintingChoice SolidTool::painting() const {
  return {.is_kept = painting_.keeps_painting,
          .new_surfaces = static_cast<PaintingChoice::NewSurfaces>(painting_.surfaces),
          .filament = static_cast<std::size_t>(painting_.filament.number - 1)};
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
  return TreatsAllAlike() || objects_.empty() ? BoundsOf(objects_) : BoundsOf({objects_.front()});
}

std::vector<Bounds> SolidTool::OtherBounds() const {
  return TreatsAllAlike() || objects_.empty() ? std::vector<Bounds>()
                                              : BoundsOf({objects_.begin() + 1, objects_.end()});
}

QString SolidTool::Describe(const JoinReport& report) const {
  if (report.edges.joined.empty()) {
    return tr("Pairs of faces joined: %1.").arg(report.joined_faces);
  }
  QStringList sentences = {tr("Pairs of openings joined: %1.").arg(report.edges.joined.size() / 2)};
  if (report.has_ledges) {
    sentences.append(tr("Flat faces between them close what differs."));
  }
  if (!report.edges.left.empty()) {
    sentences.append(
        tr("Openings left: %1. Repair can close them afterward.").arg(report.edges.left.size()));
  }
  return sentences.join(QLatin1Char(' '));
}

QString SolidTool::Describe(const CombineError& error) const {
  using Kind = CombineError::Kind;
  switch (error.kind) {
    case Kind::kNotSolid:
      return tr("“%1” is not a solid, so it can't be used. Select it alone to see its faults.")
          .arg(NameOf(error.object.value_or(ObjectId{})));
    case Kind::kCutterHasHoles:
      return tr("“%1” has holes of its own, so it can't be a hole. Cut its holes first.")
          .arg(NameOf(error.object.value_or(ObjectId{})));
    case Kind::kNoPartner: {
      const QString name = NameOf(error.object.value_or(ObjectId{}));
      return joinsOpenings()
                 ? tr("No opening of “%1” is near one of the others. Move it closer, or allow a "
                      "larger gap.")
                       .arg(name)
                 : tr("No flat face of “%1” lies against one of the others. Move it closer, or "
                      "allow a larger gap. If they overlap, use Merge.")
                       .arg(name);
    }
    case Kind::kCrossing:
      return tr(
          "The surfaces would pass through each other. Move the objects apart a little, or "
          "change how far corners may move.");
    case Kind::kNothingLeft:
      if (mode_ == Mode::kCutHoles) {
        return tr("Nothing would be left of “%1”. Make its holes smaller.")
            .arg(NameOf(error.object.value_or(ObjectId{})));
      }
      return mode_ == Mode::kSubtract
                 ? tr("Nothing would be left of “%1”. Try to swap the objects.").arg(baseName())
                 : tr("The objects have no space in common, so nothing would be left.");
    case Kind::kNoContact:
      if (mode_ == Mode::kCutHoles) {
        return tr("The holes don't touch the object, so nothing would change. Move them.");
      }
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
