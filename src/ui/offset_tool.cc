#include "offset_tool.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <variant>

#include "core/document/object_operation.h"
#include "user_settings.h"

namespace mulciber {

void OffsetTool::ObjectsChanged() {
  has_several_parts_ =
      std::ranges::any_of(document()->scene()->objects, [this](const Object& object) {
        return IsChosen(object, objects()) &&
               std::ranges::count(object.parts, PartRole::kNormal, &Part::role) > 1;
      });
}

void OffsetTool::setDistance(double millimeters) {
  constexpr double kLeastMm = 0.001;
  constexpr double kMostMm = 1000;
  if (!std::isfinite(millimeters)) {
    return;
  }
  millimeters = std::clamp(millimeters, kLeastMm, kMostMm);
  if (millimeters != distance_mm_) {
    distance_mm_ = millimeters;
    Start();
    emit changed();
  }
}

void OffsetTool::setShrinks(bool shrinks) {
  if (shrinks != shrinks_) {
    shrinks_ = shrinks;
    Start();
    emit changed();
  }
}

ObjectChangeTool::Job OffsetTool::MakeJob() const {
  OffsetObjectsRequest request{.objects = objects(),
                               .distance_mm = shrinks_ ? -distance_mm_ : distance_mm_,
                               .ground_mm = document()->GroundHeight()};
  return [request = std::move(request)](const Scene& scene, SolidProgress& progress) -> Result {
    MemoryBudget memory;
    auto done = OffsetObjects(scene, request, progress, memory);
    if (const auto* error = std::get_if<ObjectChangeError>(&done)) {
      return *error;
    }
    return std::make_shared<const OffsetObjectsResult>(
        std::get<OffsetObjectsResult>(std::move(done)));
  };
}

QString OffsetTool::TextOf(ObjectChangeError error) const {
  switch (error) {
    case ObjectChangeError::kOutOfMemory:
      return tr("There isn't enough memory for this.");
    case ObjectChangeError::kNotSolid:
      return tr("This only works with closed objects. Repair them first.");
    case ObjectChangeError::kNothingLeft:
      return tr("Nothing would be left of one of the objects. Use a smaller distance.");
    default:
      return tr(
          "The surface would run into itself at too many places. Use a smaller distance, or "
          "simplify the object first.");
  }
}

QString OffsetTool::summary() const {
  if (result() == nullptr) {
    return {};
  }
  const auto& done = static_cast<const OffsetObjectsResult&>(*result());  // See MakeJob().
  if (!done.is_changed) {
    return tr("There is nothing here that can change.");
  }
  const UserSettings& settings = UserSettings::Instance();
  const QString twice = settings.SmallLengthText(2 * distance_mm_);
  QString text =
      shrinks_ ? tr("Objects get %1 smaller from side to side, and holes wider.").arg(twice)
               : tr("Objects get %1 larger from side to side, and holes narrower.").arg(twice);
  constexpr double kLittlePart = 0.05;
  constexpr double kLittleMm = 0.005;
  if (done.most_off_mm > std::max(kLittleMm, kLittlePart * distance_mm_)) {
    text += ' ' + tr("Where many faces meet in one corner, they are up to %1 off.")
                      .arg(settings.SmallLengthText(done.most_off_mm));
  }
  constexpr double kLittleArea = 0.1;
  if (done.short_area_mm2 > kLittleArea) {
    text += ' ' + tr("There is too little room at some places, so %1 of the surface moved less.")
                      .arg(settings.AreaText(done.short_area_mm2));
  }
  if (done.has_cut_holes) {
    text += ' ' + tr("Holes are cut for this.");
  }
  if (shrinks_ && has_several_parts_) {
    text += ' ' + tr("Each part shrinks by itself, so parts that touch get a gap. Merge them first "
                     "if they belong together.");
  }
  return text;
}

}  // namespace mulciber
