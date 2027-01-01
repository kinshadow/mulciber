#include "thicken_tool.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <utility>

namespace mulciber {

void ThickenTool::setThickness(double millimeters) {
  constexpr double kThinnestMm = 0.01;
  constexpr double kThickestMm = 1000;
  if (!std::isfinite(millimeters)) {
    return;
  }
  millimeters = std::clamp(millimeters, kThinnestMm, kThickestMm);
  if (millimeters != thickness_) {
    thickness_ = millimeters;
    Start();
    emit changed();
  }
}

void ThickenTool::setOtherSide(bool other_side) {
  if (other_side != other_side_) {
    other_side_ = other_side;
    Start();
    emit changed();
  }
}

void ThickenTool::setMayCut(bool may_cut) {
  if (may_cut != may_cut_) {
    may_cut_ = may_cut;
    Start();
    emit changed();
  }
}

// These are about the objects that were selected before.
void ThickenTool::ObjectsChanged() {
  other_side_ = false;
  may_cut_ = false;
}

ObjectChangeTool::Job ThickenTool::MakeJob() const {
  ThickenObjectsRequest request{
      .objects = objects(),
      .how = {.thickness_mm = thickness_, .other_side = other_side_, .may_cut = may_cut_},
      .ground_mm = document()->GroundHeight()};
  return [request = std::move(request)](const Scene& scene, SolidProgress& progress) -> Result {
    MemoryBudget memory;
    auto done = ThickenObjects(scene, request, progress, memory);
    if (const auto* error = std::get_if<ObjectChangeError>(&done)) {
      return *error;
    }
    return std::make_shared<const ThickenedObjects>(std::get<ThickenedObjects>(std::move(done)));
  };
}

std::shared_ptr<const ThickenedObjects> ThickenTool::Thickened() const {
  return std::static_pointer_cast<const ThickenedObjects>(shared_result());  // See MakeJob().
}

QString ThickenTool::TextOf(ObjectChangeError error) const {
  switch (error) {
    case ObjectChangeError::kOutOfMemory:
      return tr("There isn't enough memory for this.");
    case ObjectChangeError::kNotInThisBuild:
      return tr("This build of the app can't do this.");
    default:
      return tr("This couldn't be done.");
  }
}

QString ThickenTool::summary() const {
  const auto done = Thickened();
  if (!done) {
    return {};
  }
  if (done->is_refused) {
    return tr(
        "This doesn't fit at the marked places. Use less, the other side, or let the surface "
        "be cut there. Repairing it first can help too.");
  }
  if (!done->is_changed) {
    return tr("All surfaces are closed already, so they have no open side.");
  }
  QString text = tr("Surfaces that become solid: %L1.").arg(done->fixed);
  if (done->short_of > 0) {
    text += ' ' + tr("There is less room behind %L1 triangles, so it is thinner there. They are "
                     "marked.")
                      .arg(done->short_of);
  }
  if (done->cut_away > 0) {
    text += ' ' + tr("Triangles of the old surface that are cut: %L1.").arg(done->cut_away);
  }
  return text;
}

std::shared_ptr<const std::vector<Facet>> ThickenTool::marked() const {
  const auto done = Thickened();
  return done && !done->marked.empty()
             ? std::shared_ptr<const std::vector<Facet>>(done, &done->marked)
             : nullptr;
}

std::shared_ptr<const std::vector<std::array<Vec3d, 2>>> ThickenTool::marked_border() const {
  const auto done = Thickened();
  return done ? std::shared_ptr<const std::vector<std::array<Vec3d, 2>>>(done, &done->marked_border)
              : nullptr;
}

std::optional<MarkedPlace> ThickenTool::marked_place() const {
  const auto facets = marked();
  return facets ? PlaceAround(*facets) : std::nullopt;
}

std::vector<std::array<Vec3d, 2>> ThickenTool::arrows() const {
  std::vector<std::array<Vec3d, 2>> result;
  const auto done = Thickened();
  if (!done || done->sides.empty()) {
    return result;
  }
  constexpr double kPartOfSize = 0.15;
  const Bounds box = document()->scene()->WorldBounds(document()->selection()).value_or(Bounds());
  const double length = thickness_ + kPartOfSize * Length(box.maximum - box.minimum);
  // More would hide what they are about.
  constexpr std::size_t kMost = 30;
  for (std::size_t i = 0; i < std::min(done->sides.size(), kMost); ++i) {
    const HollowSide& side = done->sides[i];
    const auto lines = ArrowLines(side.place, side.direction * (other_side_ ? -1 : 1), length);
    result.insert(result.end(), lines.begin(), lines.end());
  }
  return result;
}

}  // namespace mulciber
