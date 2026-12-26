#ifndef MULCIBER_UI_SCROLL_INPUT_H_
#define MULCIBER_UI_SCROLL_INPUT_H_

#include <QAbstractNativeEventFilter>
#include <QByteArray>
#include <QWheelEvent>
#include <optional>

#include "core/input/scrolling.h"
#include "platform/scroll_message.h"

namespace mulciber {

// Tells a wheel from a trackpad, also where Qt can't.
class ScrollInput : public QAbstractNativeEventFilter {
 public:
  // The app must be running. Belongs to it.
  static ScrollInput& Instance();

  // Call it once for each event, in their order.
  ScrollKind KindOf(const QWheelEvent& event);

  // Sees each message from the system before Qt does.
  bool nativeEventFilter(const QByteArray& type, void* message, qintptr* result) override;

 private:
  ScrollInput();

  ScrollDetector detector_;
  ScrollMessage last_message_;
  // To log only changes.
  std::optional<ScrollKind> last_kind_;
  Qt::KeyboardModifiers last_held_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SCROLL_INPUT_H_
