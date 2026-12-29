#include "scroll_input.h"

#include <QCoreApplication>
#include <QInputDevice>
#include <QLoggingCategory>

#include "user_settings.h"

Q_LOGGING_CATEGORY(lcInput, "mulciber.input")

namespace mulciber {
namespace {

#ifdef Q_OS_WIN
constexpr bool kUsesSteps = true;
#else
// Qt knows the device there, and good wheels have fine steps too.
constexpr bool kUsesSteps = false;
#endif

}  // namespace

ScrollInput::ScrollInput() : detector_(kUsesSteps) {
  QCoreApplication::instance()->installNativeEventFilter(this);
}

ScrollInput& ScrollInput::Instance() {
  static ScrollInput instance;
  return instance;
}

bool ScrollInput::nativeEventFilter(const QByteArray& type, void* message, qintptr* /*result*/) {
  if (type == "windows_generic_MSG") {
    last_message_ = ReadScrollMessage(message).value_or(last_message_);
  }
  return false;
}

ScrollKind ScrollInput::KindOf(const QWheelEvent& event) {
  // Two items may ask about the same event, and the detector must see it once.
  if (last_kind_ && event.timestamp() != 0 && event.timestamp() == last_timestamp_ &&
      event.angleDelta() == last_step_ && event.modifiers() == last_held_) {
    return *last_kind_;
  }
  last_timestamp_ = event.timestamp();
  last_step_ = event.angleDelta();
  const bool is_touchpad =
      event.device() != nullptr && event.device()->type() == QInputDevice::DeviceType::TouchPad;
  const ScrollKind kind =
      detector_.KindOf({.is_from_trackpad = is_touchpad || last_message_.is_from_trackpad,
                        .is_pinch = last_message_.is_pinch,
                        .x = event.angleDelta().x(),
                        .y = event.angleDelta().y(),
                        .milliseconds = static_cast<std::int64_t>(event.timestamp())},
                       UserSettings::Instance().settings().controls.scroll_means);
  if (kind != last_kind_ || event.modifiers() != last_held_) {
    last_kind_ = kind;
    last_held_ = event.modifiers();
    const char* const names[] = {"a wheel", "two fingers", "pinching"};
    qCInfo(lcInput) << "scrolling with" << names[static_cast<int>(kind)]
                    << "- system says trackpad:" << (is_touchpad || last_message_.is_from_trackpad)
                    << "step:" << event.angleDelta() << "keys:" << event.modifiers();
  }
  return kind;
}

}  // namespace mulciber
