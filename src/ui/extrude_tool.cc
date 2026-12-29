#include "extrude_tool.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "core/document/arrange.h"
#include "core/document/extrude_objects.h"
#include "user_settings.h"

namespace mulciber {

void ExtrudeTool::ObjectsChanged() {
  lowest_mm_ = 0;
  highest_mm_ = 0;
  if (const auto bounds = ExactBounds(*document()->scene(), document()->selection())) {
    const double ground = document()->GroundHeight();
    lowest_mm_ = std::max(bounds->minimum.z - ground, 0.0);
    highest_mm_ = std::max(bounds->maximum.z - ground, lowest_mm_);
  }
  constexpr double kPart = 0.1;
  height_mm_ = lowest_mm_ + (highest_mm_ - lowest_mm_) * kPart;
}

void ExtrudeTool::setHeight(double millimeters) {
  if (!std::isfinite(millimeters)) {
    return;
  }
  const double height = std::clamp(millimeters, lowest_mm_, highest_mm_);
  if (height != height_mm_) {
    height_mm_ = height;
    Start();
    emit changed();
  }
}

ObjectChangeTool::Job ExtrudeTool::MakeJob() const {
  const double ground = document()->GroundHeight();
  ExtrudeRequest request{
      .copies = document()->selection(), .height_mm = ground + height_mm_, .ground_mm = ground};
  return [request = std::move(request)](const Scene& scene, SolidProgress& progress) -> Result {
    auto done = ExtrudeObjectsDown(scene, request, progress);
    if (const auto* error = std::get_if<ObjectChangeError>(&done)) {
      return *error;
    }
    return std::make_shared<const ChangedObjects>(std::get<ChangedObjects>(std::move(done)));
  };
}

QString ExtrudeTool::TextOf(ObjectChangeError error) const {
  switch (error) {
    case ObjectChangeError::kOutOfMemory:
      return tr("There isn't enough memory for this.");
    case ObjectChangeError::kNotSolid:
      return tr("An object isn't a closed solid. Repair it first.");
    case ObjectChangeError::kNothingLeft:
      return tr("All of an object is below this height.");
    default:
      return tr("This couldn't be extruded.");
  }
}

QString ExtrudeTool::summary() const {
  if (result() == nullptr) {
    return {};
  }
  if (!result()->is_changed) {
    return tr("Nothing is below this height.");
  }
  return tr("The outline at %1 goes straight down to the plate.")
      .arg(UserSettings::Instance().LengthText(height_mm_));
}

}  // namespace mulciber
