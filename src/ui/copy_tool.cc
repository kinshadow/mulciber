#include "copy_tool.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "core/document/part_edit.h"
#include "core/document/place.h"

namespace mulciber {
namespace {

// Where the middle of the circle is, seen from the original, for each axis.
Vec3d ToCenter(Axis axis) {
  return axis == Axis::kZ ? Vec3d{-1, 0, 0} : axis == Axis::kX ? Vec3d{0, 1, 0} : Vec3d{1, 0, 0};
}

}  // namespace

CopyTool::CopyTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
    if (hovered_hit_ && !hovered_) {
      Hover(hovered_hit_);
    }
  });
}

void CopyTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &CopyTool::SelectionChanged);
    connect(document_, &DocumentModel::selectionChanged, this, &CopyTool::SelectionChanged);
    connect(document_, &DocumentModel::isolationChanged, this, &CopyTool::SelectionChanged);
  }
  emit documentChanged();
}

void CopyTool::setActive(bool active) {
  if (active == is_active_ || (active && (!document_ || document_->selection().empty()))) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  ForgetClicks();
  if (active) {
    ChooseRadius();
  }
  UpdatePreview();
}

void CopyTool::SelectionChanged() {
  if (!is_active_ || is_applying_) {
    return;
  }
  if (document_->selection().empty()) {
    setActive(false);
    return;
  }
  features_.KeepOnly(*document_->scene());
  ForgetClicks();
  ChooseRadius();
  UpdatePreview();
}

void CopyTool::ForgetClicks() {
  hovered_hit_.reset();
  hovered_.reset();
  waiting_click_.reset();
  place_.reset();
}

void CopyTool::back() {
  if (place_ || waiting_click_) {
    ForgetClicks();
    UpdatePreview();
  } else {
    setActive(false);
  }
}

void CopyTool::setPattern(int pattern) {
  const auto chosen = static_cast<Pattern>(std::clamp(pattern, 0, 2));
  if (chosen != pattern_) {
    pattern_ = chosen;
    ForgetClicks();
    UpdatePreview();
  }
}

void CopyTool::SetNumber(double& number, double value) {
  if (std::isfinite(value) && value != number) {
    number = value;
    UpdatePreview();
  }
}

void CopyTool::SetCount(int& number, int value, int least) {
  const int count = std::clamp(value, least, kMostCopies);
  if (count != number) {
    number = count;
    UpdatePreview();
  }
}

void CopyTool::setRadius(double millimeters) {
  if (std::isfinite(millimeters)) {
    SetNumber(radius_, std::abs(millimeters));
  }
}

void CopyTool::setSweep(double degrees) {
  if (std::isfinite(degrees) && degrees != 0) {
    SetNumber(circle_.sweep_degrees, std::clamp(degrees, -360.0, 360.0));
  }
}

void CopyTool::setTurnsAlong(bool value) {
  if (value != circle_.turns_along) {
    circle_.turns_along = value;
    UpdatePreview();
  }
}

void CopyTool::setAxis(int axis) {
  const auto chosen = static_cast<Axis>(std::clamp(axis, 0, 2));
  if (chosen != axis_) {
    axis_ = chosen;
    ChooseRadius();
    UpdatePreview();
  }
}

void CopyTool::setSide(int side) {
  const auto chosen = static_cast<Side>(std::clamp(side, 0, 5));
  if (chosen != side_) {
    side_ = chosen;
    UpdatePreview();
  }
}

std::optional<Feature> CopyTool::FeatureAt(const PickHit& hit) {
  return hit.is_on_cut ? std::nullopt : features_.At(*document_->scene(), {hit, 0});
}

void CopyTool::Hover(const std::optional<PickHit>& hit) {
  if (!is_active_ || (!hit && !hovered_hit_)) {
    return;
  }
  hovered_hit_ = hit;
  hovered_.reset();
  if (hit && uses_clicks()) {
    hovered_ = FeatureAt(*hit);
    if (hovered_ && hovered_->kind != Feature::Kind::kFace &&
        (pattern_ == Pattern::kMirror || !IsRoundThing(*hovered_))) {
      hovered_.reset();
    }
  }
  emit changed();
}

void CopyTool::Click(const PickHit& hit) {
  if (!uses_clicks() || hit.is_on_cut) {
    return;
  }
  hovered_.reset();
  hovered_hit_.reset();
  waiting_click_ = hit;
  UseWaitingClick();
}

void CopyTool::UseWaitingClick() {
  if (!waiting_click_) {
    return;
  }
  const PickHit click = *waiting_click_;
  const std::optional<Feature> feature = FeatureAt(click);
  if (!feature) {
    if (!FeatureCache::MeshOf(*document_->scene(), click)) {
      waiting_click_.reset();
    }
    return;
  }
  waiting_click_.reset();
  place_.reset();
  const bool is_flat = feature->kind == Feature::Kind::kFace;
  if (is_flat || (pattern_ == Pattern::kCircle && IsRoundThing(*feature))) {
    place_ = feature;
    UpdatePreview();
    return;
  }
  UpdatePreview();
  problem_ = pattern_ == Pattern::kMirror
                 ? tr("Click a flat face to mirror at.")
                 : tr("Click a round hole, a pin or a flat face to go around.");
  emit changed();
}

std::optional<CopyTool::Original> CopyTool::FindOriginal() const {
  if (!document_ || document_->selection().empty()) {
    return std::nullopt;
  }
  const Scene& scene = *document_->scene();
  const Selection& selection = document_->selection();
  const auto whole = ExactBounds(scene, selection);
  if (!whole) {
    return std::nullopt;
  }
  if (const auto& part = document_->selected_part()) {
    const auto alone = WithOnlyPart(scene, *selection.begin(), *part);
    const auto bounds = alone ? ExactBounds(*alone, selection) : std::nullopt;
    return bounds ? std::optional(Original{*bounds, whole->center()}) : std::nullopt;
  }
  return Original{*whole, std::nullopt};
}

void CopyTool::ChooseRadius() {
  const auto original = FindOriginal();
  if (!original) {
    return;
  }
  const Vec3d size = original->bounds.size();
  // So that the usual six don't touch each other.
  constexpr double kRoom = 1.5;
  radius_ = kRoom * std::max({size.x, size.y, axis_ == Axis::kZ ? 0 : size.z});
  if (original->middle_of_object) {
    const Vec3d axis = Direction(axis_);
    const Vec3d between = *original->middle_of_object - original->bounds.center();
    const double distance = Length(between - axis * Dot(between, axis));
    constexpr double kInTheMiddle = 0.01;
    if (distance > kInTheMiddle) {
      radius_ = distance;
    }
  }
}

std::vector<Matrix4> CopyTool::Changes(const Original& original) const {
  const Bounds& bounds = original.bounds;
  if (pattern_ == Pattern::kRows) {
    return ChangesFor(grid_, bounds.size());
  }
  if (pattern_ == Pattern::kCircle) {
    CircleCopies circle = circle_;
    if (place_) {
      circle.center = place_->kind == Feature::Kind::kFace ? MiddleOfFace(*place_) : place_->point;
      circle.axis = place_->direction;
      // The same way around wherever it was clicked, as seen from above, the front or the right.
      const Vec3d& axis = circle.axis;
      constexpr double kLevel = 1e-6;
      const double up = std::abs(axis.z) > kLevel   ? axis.z
                        : std::abs(axis.y) > kLevel ? -axis.y
                                                    : axis.x;
      if (up < 0) {
        circle.axis = axis * -1;
      }
    } else {
      circle.axis = Direction(axis_);
      Vec3d toward = ToCenter(axis_);
      if (original.middle_of_object) {
        const Vec3d between = *original.middle_of_object - bounds.center();
        const Vec3d across = between - circle.axis * Dot(between, circle.axis);
        constexpr double kInTheMiddle = 0.01;
        if (Length(across) > kInTheMiddle) {
          toward = Normalized(across);
        }
      }
      circle.center = bounds.center() + toward * radius_;
    }
    return ChangesFor(circle, bounds.center());
  }
  if (place_) {
    return {MirroringAt(place_->point, place_->direction)};
  }
  const Vec3d normal = Direction(static_cast<Axis>(static_cast<int>(side_) / 2));
  if (original.middle_of_object) {
    return {MirroringAt(*original.middle_of_object, normal)};
  }
  const bool is_high = static_cast<int>(side_) % 2 == 0;
  const Vec3d corner = is_high ? bounds.maximum : bounds.minimum;
  return {MirroringAt(corner + normal * (is_high ? mirror_gap_ / 2 : -mirror_gap_ / 2), normal)};
}

void CopyTool::UpdatePreview() {
  preview_.reset();
  added_.clear();
  problem_.clear();
  const auto original = is_active_ ? FindOriginal() : std::nullopt;
  if (!original) {
    emit changed();
    return;
  }
  const std::vector<Matrix4> changes = Changes(*original);
  const bool is_single = pattern_ == Pattern::kRows && grid_.counts == std::array{1, 1, 1};
  if (changes.empty()) {
    if (!is_single) {
      problem_ = tr("That would be more than %1 copies.").arg(kMostCopies);
    }
  } else if (auto result = WithChangedCopies(*document_->scene(), document_->selection(),
                                             document_->selected_part(), changes,
                                             [this] { return document_->NewObjectId(); })) {
    preview_ = std::make_shared<const Scene>(std::move(result->scene));
    added_ = std::move(result->added);
  } else {
    problem_ = isPart() ? tr("That object is locked, or the copies would be too far away.")
                        : tr("That would be too far away.");
  }
  emit changed();
}

void CopyTool::apply() {
  if (!canApply()) {
    return;
  }
  const ScenePtr result = preview_;
  Selection selection = document_->selection();
  selection.insert(added_.begin(), added_.end());
  const bool has_new_objects = !added_.empty();
  is_applying_ = true;
  document_->CommitPreview(pattern_ == Pattern::kMirror ? tr("Mirrored Copy") : tr("Make Copies"),
                           *result);
  if (has_new_objects) {
    document_->SetSelection(std::move(selection));
  }
  is_applying_ = false;
  setActive(false);
}

}  // namespace mulciber
