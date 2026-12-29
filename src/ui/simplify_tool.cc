#include "simplify_tool.h"

#include <QLocale>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <utility>

#include "user_settings.h"

namespace mulciber {
namespace {

QString CountText(std::size_t count) { return QLocale().toString(static_cast<qulonglong>(count)); }

}  // namespace

void SimplifyTool::ObjectsChanged() {
  const std::size_t half = CountTriangles(*document()->scene(), objects()) / 2;
  count_ = static_cast<int>(
      std::min<std::size_t>(half, static_cast<std::size_t>(std::numeric_limits<int>::max())));
}

void SimplifyTool::setByCount(bool by_count) {
  if (by_count != by_count_) {
    by_count_ = by_count;
    Start();
    emit changed();
  }
}

void SimplifyTool::setChange(double millimeters) {
  constexpr double kSmallest = 0.0001;
  constexpr double kLargest = 1000;
  const double change = std::clamp(millimeters, kSmallest, kLargest);
  if (!std::isfinite(millimeters) || change == change_mm_) {
    return;
  }
  change_mm_ = change;
  if (!by_count_) {
    Start();
  }
  emit changed();
}

void SimplifyTool::setCount(int count) {
  constexpr int kFewest = 4;
  count = std::max(count, kFewest);
  if (count == count_) {
    return;
  }
  count_ = count;
  if (by_count_) {
    Start();
  }
  emit changed();
}

ObjectChangeTool::Job SimplifyTool::MakeJob() const {
  SimplifyRequest request{.objects = objects(), .ground_mm = document()->GroundHeight()};
  if (by_count_) {
    request.triangles = static_cast<std::size_t>(count_);
  } else {
    request.most_mm = change_mm_;
  }
  return [request = std::move(request)](const Scene& scene, SolidProgress& progress) -> Result {
    MemoryBudget memory;
    auto done = SimplifyObjects(scene, request, progress, memory);
    if (const auto* error = std::get_if<ObjectChangeError>(&done)) {
      return *error;
    }
    return std::make_shared<const SimplifiedObjects>(std::get<SimplifiedObjects>(std::move(done)));
  };
}

QString SimplifyTool::TextOf(ObjectChangeError error) const {
  switch (error) {
    case ObjectChangeError::kOutOfMemory:
      return tr("There isn't enough memory for this.");
    case ObjectChangeError::kNotInThisBuild:
      return tr("This build of the app can't simplify.");
    default:
      return tr("This couldn't be simplified.");
  }
}

QString SimplifyTool::summary() const {
  // Only MakeJob() makes results.
  const auto* const now = static_cast<const SimplifiedObjects*>(result());
  if (now == nullptr) {
    return {};
  }
  const QString kept = now->kept_for_colors == 0
                           ? QString()
                           : ' ' + tr("%1 of them stay, to keep the lines between colors.")
                                       .arg(CountText(now->kept_for_colors));
  if (now->after == now->before) {
    return tr("Nothing to take out of these %1 triangles.").arg(CountText(now->before)) + kept;
  }
  return tr("From %1 to %2 triangles. The surface moves by up to %3.")
             .arg(CountText(now->before), CountText(now->after),
                  UserSettings::Instance().SmallLengthText(now->change_mm)) +
         kept;
}

}  // namespace mulciber
