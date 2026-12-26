#ifndef MULCIBER_PLATFORM_SCROLL_MESSAGE_H_
#define MULCIBER_PLATFORM_SCROLL_MESSAGE_H_

#include <optional>

namespace mulciber {

// What Windows knows about scrolling, but Qt doesn't pass on.
struct ScrollMessage {
  bool is_from_trackpad = false;
  // Windows turns pinching into scrolling with Ctrl. This is true only if the key itself is up. On
  // some computers it seems to be down, so then nothing tells pinching from scrolling with Ctrl.
  bool is_pinch = false;
};

// `message` is a MSG that is being handled now. Nothing if it isn't about scrolling. Always nothing
// on other systems.
std::optional<ScrollMessage> ReadScrollMessage(const void* message);

}  // namespace mulciber

#endif  // MULCIBER_PLATFORM_SCROLL_MESSAGE_H_
