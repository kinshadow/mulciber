#include "core/input/scrolling.h"

namespace mulciber {

ScrollKind ScrollDetector::KindOf(const ScrollEvent& event, ScrollMeans means) {
  if (event.is_pinch) {
    return ScrollKind::kPinch;
  }
  if (means != ScrollMeans::kDetect) {
    return means == ScrollMeans::kWheel ? ScrollKind::kWheel : ScrollKind::kTwoFingers;
  }
  constexpr int kNotch = 120;
  // Within one movement of the fingers, some steps can be as large as a notch.
  constexpr std::int64_t kPauseMs = 500;
  const bool has_fine_steps = uses_steps_ && (event.x % kNotch != 0 || event.y % kNotch != 0);
  const bool goes_on = last_trackpad_ && event.milliseconds >= *last_trackpad_ &&
                       event.milliseconds - *last_trackpad_ < kPauseMs;
  if (event.is_from_trackpad || has_fine_steps || (uses_steps_ && goes_on)) {
    last_trackpad_ = event.milliseconds;
    return ScrollKind::kTwoFingers;
  }
  return ScrollKind::kWheel;
}

}  // namespace mulciber
