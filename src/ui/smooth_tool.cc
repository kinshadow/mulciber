#include "smooth_tool.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>

#include "core/document/simplify_objects.h"
#include "core/document/smooth_objects.h"
#include "user_settings.h"

namespace mulciber {

void SmoothTool::ObjectsChanged() {
  constexpr std::size_t kFew = 500;
  has_few_triangles_ = CountTriangles(*document()->scene(), objects()) < kFew * objects().size();
}

void SmoothTool::setStrength(int percent) {
  constexpr int kMost = 100;
  percent = std::clamp(percent, 1, kMost);
  if (percent != strength_) {
    strength_ = percent;
    Start();
    emit changed();
  }
}

ObjectChangeTool::Job SmoothTool::MakeJob() const {
  constexpr double kPercent = 0.01;
  SmoothRequest request{.objects = objects(),
                        .strength = strength_ * kPercent,
                        .ground_mm = document()->GroundHeight()};
  return [request = std::move(request)](const Scene& scene, SolidProgress& progress) -> Result {
    MemoryBudget memory;
    auto done = SmoothObjects(scene, request, progress, memory);
    if (const auto* error = std::get_if<ObjectChangeError>(&done)) {
      return *error;
    }
    return std::make_shared<const ChangedObjects>(std::get<ChangedObjects>(std::move(done)));
  };
}

QString SmoothTool::TextOf(ObjectChangeError error) const {
  switch (error) {
    case ObjectChangeError::kOutOfMemory:
      return tr("There isn't enough memory for this.");
    case ObjectChangeError::kNotInThisBuild:
      return tr("This build of the app can't smooth.");
    default:
      return tr("This couldn't be smoothed.");
  }
}

QString SmoothTool::summary() const {
  if (result() == nullptr) {
    return {};
  }
  const QString few =
      has_few_triangles_ ? ' ' + tr("Objects of only a few triangles hardly change.") : QString();
  if (!result()->is_changed) {
    return tr("Nothing to smooth.") + few;
  }
  return tr("The surface moves by up to %1.")
             .arg(UserSettings::Instance().SmallLengthText(result()->change_mm)) +
         few;
}

}  // namespace mulciber
