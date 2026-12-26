#ifndef MULCIBER_CORE_INPUT_SCROLLING_H_
#define MULCIBER_CORE_INPUT_SCROLLING_H_

#include <cstdint>
#include <optional>

namespace mulciber {

// What the user says about scrolling, since not every system can tell a trackpad from a wheel.
enum class ScrollMeans { kDetect, kWheel, kTrackpad };

enum class ScrollKind { kWheel, kTwoFingers, kPinch };

// One event, as the system reports it.
struct ScrollEvent {
  bool is_from_trackpad = false;  // For sure. If false, it may still be from one.
  bool is_pinch = false;
  // 120 is one notch of a usual wheel.
  int x = 0;
  int y = 0;
  std::int64_t milliseconds = 0;  // From any clock.
};

// Tells what the user does when scrolling.
class ScrollDetector {
 public:
  // If `uses_steps` is true, steps that no usual wheel makes are taken for a trackpad.
  explicit ScrollDetector(bool uses_steps) : uses_steps_(uses_steps) {}

  ScrollKind KindOf(const ScrollEvent& event, ScrollMeans means);

 private:
  bool uses_steps_;
  std::optional<std::int64_t> last_trackpad_;  // When it was last used.
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_INPUT_SCROLLING_H_
