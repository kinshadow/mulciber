#include "platform/scroll_message.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace mulciber {

#ifdef _WIN32

std::optional<ScrollMessage> ReadScrollMessage(const void* message) {
  const auto& received = *static_cast<const MSG*>(message);
  if (received.message != WM_MOUSEWHEEL && received.message != WM_MOUSEHWHEEL) {
    return std::nullopt;
  }
  ScrollMessage result;
  INPUT_MESSAGE_SOURCE source{};
  result.is_from_trackpad =
      GetCurrentInputMessageSource(&source) != 0 && source.deviceType == IMDT_TOUCHPAD;
  const bool has_ctrl = (GET_KEYSTATE_WPARAM(received.wParam) & MK_CONTROL) != 0;
  const bool holds_ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
  result.is_pinch = has_ctrl && !holds_ctrl;
  return result;
}

#else

std::optional<ScrollMessage> ReadScrollMessage(const void* /*message*/) { return std::nullopt; }

#endif

}  // namespace mulciber
