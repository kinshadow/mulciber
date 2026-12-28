#include "hollow_tool.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "background.h"
#include "core/document/part_edit.h"
#include "core/document/screw_place.h"
#include "user_settings.h"

namespace mulciber {
namespace {

QString TextOf(CavityError error) {
  switch (error) {
    case CavityError::kNotSolid:
      return HollowTool::tr("This object isn't a closed solid. Repair it first.");
    case CavityError::kNoRoom:
      return HollowTool::tr("Walls this thick leave no space inside.");
    default:
      return HollowTool::tr("This object can't be hollowed.");
  }
}

Feature RingAt(const DrainHole& drain, double radius) {
  constexpr int kSides = 48;
  Feature result;
  result.point = drain.point;
  result.direction = drain.outward;
  const Matrix4 frame = ScrewToWorld({drain.point, drain.outward});
  const auto corner = [&](int i) {
    const double angle = 2 * std::numbers::pi * i / kSides;
    return frame.TransformPoint({radius * std::cos(angle), radius * std::sin(angle), 0});
  };
  for (int i = 0; i < kSides; ++i) {
    result.outline.push_back({corner(i), corner(i + 1)});
  }
  return result;
}

}  // namespace

HollowTool::HollowTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &HollowTool::changed);
}

HollowTool::~HollowTool() { StopWork(); }

void HollowTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &HollowTool::Restart);
    connect(document_, &DocumentModel::selectionChanged, this, &HollowTool::Restart);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void HollowTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  Restart();
  emit changed();
}

void HollowTool::Restart() {
  if (!is_active_ && !copy_) {
    return;
  }
  StopWork();
  copy_.reset();
  drains_.clear();
  cavity_.reset();
  hovered_.reset();
  preview_.reset();
  problem_.clear();
  if (is_active_) {
    const Selection& selection = document_->selection();
    if (selection.size() == 1) {
      copy_ = *selection.begin();
      FindSpace();
    } else {
      problem_ = tr("Select one object.");
    }
  }
  emit changed();
}

void HollowTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
  if (timer_ != 0) {
    killTimer(timer_);
    timer_ = 0;
  }
  SetProgress(1);
}

void HollowTool::SetProgress(double progress) {
  if (progress != progress_) {
    progress_ = progress;
    emit progressChanged();
  }
}

void HollowTool::timerEvent(QTimerEvent* /*event*/) {
  if (running_) {
    SetProgress(running_->fraction());
  }
}

void HollowTool::setWall(double millimeters) {
  constexpr double kThinnest = 0.2;
  constexpr double kThickest = 100;
  const double wall = std::clamp(millimeters, kThinnest, kThickest);
  if (!std::isfinite(millimeters) || wall == wall_) {
    return;
  }
  wall_ = wall;
  FindSpace();
  emit changed();
}

void HollowTool::setDrainWidth(double millimeters) {
  constexpr double kNarrowest = 0.5;
  constexpr double kWidest = 100;
  const double width = std::clamp(millimeters, kNarrowest, kWidest);
  if (!std::isfinite(millimeters) || width == drain_width_) {
    return;
  }
  drain_width_ = width;
  hovered_.reset();
  if (cavity_ && !drains_.empty()) {
    MakePreview();
  }
  emit changed();
}

double HollowTool::LongestDrain() const { return 3 * wall_ + drain_width_; }

void HollowTool::FindSpace() {
  if (!copy_) {
    return;
  }
  const InstanceId copy = *copy_;
  StopWork();
  cavity_.reset();
  preview_.reset();
  hovered_.reset();
  problem_.clear();
  const ScenePtr scene = document_->scene();
  const auto object = std::ranges::find(scene->objects, copy.object, &Object::id);
  if (object == scene->objects.end() || !CanEditParts(*object)) {
    problem_ = tr("A copy of this object is locked.");
    return;
  }
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  SetProgress(0);
  constexpr int kInterval = 100;
  timer_ = startTimer(kInterval);
  RunInBackground<CavityResult>(
      this,
      [work, scene, copy, wall = wall_] {
        return std::make_shared<const std::variant<ObjectCavity, CavityError>>(
            FindCavity(*scene, copy, wall, *work));
      },
      [this, work](const CavityResult& result) { ReceiveSpace(work, result); });
}

void HollowTool::ReceiveSpace(const std::shared_ptr<SolidProgress>& work,
                              const CavityResult& result) {
  if (work != running_) {
    return;
  }
  StopWork();
  if (const auto* error = std::get_if<CavityError>(result.get())) {
    problem_ = TextOf(*error);
  } else {
    cavity_ = std::shared_ptr<const ObjectCavity>(result, &std::get<ObjectCavity>(*result));
    MakePreview();
  }
  emit changed();
}

void HollowTool::MakePreview() {
  StopWork();
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  const auto missed = std::ranges::count_if(drains_, [&](const DrainHole& drain) {
    return !DrainDepth(*cavity_, drain, LongestDrain());
  });
  problem_ = missed == 0 ? QString()
                         : tr("%n drain hole(s) no longer reach the inside, and are left out.",
                              nullptr, static_cast<int>(missed));
  RunInBackground<SceneResult>(
      this,
      [work, scene = document_->scene(), cavity = cavity_,
       request = HollowRequest{.drains = drains_,
                               .drain_width_mm = drain_width_,
                               .longest_drain_mm = LongestDrain()}] {
        return std::make_shared<const std::variant<Scene, CavityError>>(
            WithCavity(*scene, *cavity, request, *work));
      },
      [this, work](const SceneResult& result) { ReceivePreview(work, result); });
}

void HollowTool::ReceivePreview(const std::shared_ptr<SolidProgress>& work,
                                const SceneResult& result) {
  if (work != running_) {
    return;
  }
  StopWork();
  preview_.reset();
  if (const auto* error = std::get_if<CavityError>(result.get())) {
    problem_ = TextOf(*error);
  } else {
    preview_ = ScenePtr(result, &std::get<Scene>(*result));
  }
  emit changed();
}

QString HollowTool::summary() const {
  if (!cavity_) {
    return {};
  }
  const double part = cavity_->space.volume_mm3 / cavity_->space.solid_volume_mm3;
  return tr("Takes out %1, %2 % of the object.")
      .arg(UserSettings::Instance().VolumeText(cavity_->space.volume_mm3))
      .arg(std::lround(part * 100));
}

void HollowTool::Hover(const std::optional<PickHit>& hit) {
  const bool had_place = hovered_.has_value();
  hovered_.reset();
  if (cavity_ && hit && !hit->is_on_cut && hit->instance == copy_) {
    hovered_ = RingAt({hit->point, hit->normal}, drain_width_ / 2);
  }
  if (had_place || hovered_) {
    emit changed();
  }
}

void HollowTool::Click(const PickHit& hit) {
  if (!cavity_ || hit.is_on_cut) {
    return;
  }
  if (hit.instance != copy_) {
    problem_ = tr("That is another object.");
    emit changed();
    return;
  }
  AddDrain({hit.point, hit.normal});
}

void HollowTool::addDrainAtBottom() {
  if (cavity_) {
    AddDrain(DrainAtBottom(*cavity_));
  }
}

void HollowTool::AddDrain(const DrainHole& drain) {
  if (!DrainDepth(*cavity_, drain, LongestDrain())) {
    problem_ = tr("A drain hole there doesn't reach the inside.");
  } else {
    drains_.push_back(drain);
    MakePreview();
  }
  emit changed();
}

void HollowTool::removeLastDrain() {
  if (!drains_.empty()) {
    drains_.pop_back();
    if (cavity_) {
      MakePreview();
    }
    emit changed();
  }
}

void HollowTool::apply() {
  if (canApply()) {
    const ScenePtr result = preview_;
    setActive(false);
    document_->CommitPreview(tr("Hollow"), *result);
  }
}

}  // namespace mulciber
