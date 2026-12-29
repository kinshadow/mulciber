#include "input_catcher.h"

#include <QGuiApplication>
#include <QKeySequence>
#include <QNativeGestureEvent>
#include <QStyleHints>
#include <array>
#include <optional>
#include <string>
#include <utility>

#include "controls.h"
#include "core/input/input_map.h"
#include "scroll_input.h"

namespace mulciber {
namespace {

bool IsLeftToTheWindow(const QKeyEvent& event) {
  return event.key() == Qt::Key_Tab || event.key() == Qt::Key_Backtab ||
         event.key() == Qt::Key_Escape;
}

// The digit on the key that was pressed with Shift, which Qt reports as another character. How to
// tell depends on the system.
std::optional<char> DigitUnderShift(const QKeyEvent& event) {
  const QString platform = QGuiApplication::platformName();
  if (platform == u"windows") {
    const quint32 key = event.nativeVirtualKey();  // The same for every keyboard layout.
    return key >= '0' && key <= '9' ? std::optional(static_cast<char>(key)) : std::nullopt;
  }
  if ((platform == u"xcb" || platform.startsWith(u"wayland")) && event.nativeScanCode() != 0) {
    // The upper row, from 1 to 0.
    constexpr quint32 kFirst = 10;
    const quint32 place = event.nativeScanCode() - kFirst;
    return place < 10 ? std::optional("1234567890"[place]) : std::nullopt;
  }
  // As on an American keyboard.
  constexpr std::string_view kShifted = ")!@#$%^&*(";
  const std::size_t digit =
      event.key() < 128 ? kShifted.find(static_cast<char>(event.key())) : std::string_view::npos;
  return digit != std::string_view::npos ? std::optional(static_cast<char>('0' + digit))
                                         : std::nullopt;
}

// The name of a key, and the held keys that belong to it.
std::pair<std::string, Qt::KeyboardModifiers> KeyOf(const QKeyEvent& event) {
  Qt::KeyboardModifiers held = event.modifiers();
  const int key = event.key();
  const bool is_symbol =
      key > Qt::Key_Space && key < 128 && !(key >= Qt::Key_A && key <= Qt::Key_Z);
  if (is_symbol && held.testFlag(Qt::ShiftModifier)) {
    if (const auto digit = DigitUnderShift(event)) {
      return {std::string(1, *digit), held};
    }
    if (key < Qt::Key_0 || key > Qt::Key_9) {
      // Shift is only how this keyboard makes it, as with "+".
      held.setFlag(Qt::ShiftModifier, false);
    }
  }
  return {QKeySequence(key).toString(QKeySequence::PortableText).toStdString(), held};
}

}  // namespace

InputCatcher::InputCatcher(QQuickItem* parent) : QQuickItem(parent) {
  setAcceptedMouseButtons(Qt::AllButtons);
  setActiveFocusOnTab(true);
}

void InputCatcher::Catch(Qt::KeyboardModifiers held, const std::string& input) {
  // The table has no name for this key: Windows, or Control on macOS.
  const auto normalized =
      held.testFlag(Qt::MetaModifier) ? std::nullopt : NormalizeInput(WithHeldKeys(held, input));
  if (normalized) {
    emit caught(QString::fromStdString(*normalized));
  } else {
    emit refused();
  }
}

void InputCatcher::setWatched(QQuickItem* item) {
  if (item == watched_) {
    return;
  }
  if (watched_) {
    watched_->removeEventFilter(this);
  }
  watched_ = item;
  if (watched_) {
    watched_->installEventFilter(this);
  }
  emit watchedChanged();
}

bool InputCatcher::eventFilter(QObject* object, QEvent* event) {
  if (object != watched_) {
    return QQuickItem::eventFilter(object, event);
  }
  switch (event->type()) {
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress:
      if (IsLeftToTheWindow(static_cast<const QKeyEvent&>(*event))) {
        return false;
      }
      return this->event(event);
    case QEvent::MouseButtonPress:
      watched_->forceActiveFocus(Qt::MouseFocusReason);
      NotePress(static_cast<const QMouseEvent&>(*event));
      return false;
    case QEvent::MouseMove:
      mouseMoveEvent(static_cast<QMouseEvent*>(event));
      return false;
    case QEvent::MouseButtonRelease:
      mouseReleaseEvent(static_cast<QMouseEvent*>(event));
      return false;
    case QEvent::MouseButtonDblClick:
      is_double_click_ = true;
      return false;
    case QEvent::UngrabMouse:
      button_ = Qt::NoButton;
      return false;
    case QEvent::Wheel:
      wheelEvent(static_cast<QWheelEvent*>(event));
      return false;
    case QEvent::NativeGesture:
      this->event(event);
      return false;
    default:
      return false;
  }
}

bool InputCatcher::event(QEvent* event) {
  if (event->type() == QEvent::ShortcutOverride) {
    // Otherwise it would start what it means now.
    if (!IsLeftToTheWindow(static_cast<const QKeyEvent&>(*event))) {
      event->accept();
      return true;
    }
  } else if (event->type() == QEvent::NativeGesture) {
    const auto& gesture = static_cast<const QNativeGestureEvent&>(*event);
    if (gesture.gestureType() == Qt::ZoomNativeGesture) {
      Catch(gesture.modifiers(), "Pinch");
      return true;
    }
  }
  return QQuickItem::event(event);
}

void InputCatcher::keyPressEvent(QKeyEvent* event) {
  if (IsLeftToTheWindow(*event)) {
    event->ignore();
    return;
  }
  constexpr std::array kHeldKeys = {std::pair(Qt::Key_Control, "Ctrl"),
                                    std::pair(Qt::Key_Shift, "Shift"),
                                    std::pair(Qt::Key_Alt, "Alt")};
  for (const auto& [key, name] : kHeldKeys) {
    if (event->key() == key) {
      if (catches_held_keys_) {
        emit caught(QString::fromLatin1(name));
      }
      return;
    }
  }
  if (event->key() == Qt::Key_Meta || event->key() == Qt::Key_AltGr ||
      event->key() == Qt::Key_unknown || event->key() == 0 || event->isAutoRepeat()) {
    return;
  }
  const auto [name, held] = KeyOf(*event);
  is_key_ = true;
  Catch(held, name);
  is_key_ = false;
}

void InputCatcher::mousePressEvent(QMouseEvent* event) {
  forceActiveFocus(Qt::MouseFocusReason);
  NotePress(*event);
}

void InputCatcher::NotePress(const QMouseEvent& event) {
  if (button_ == Qt::NoButton) {
    button_ = event.button();
    start_ = event.position();
    is_drag_ = false;
    is_double_click_ = false;
  }
}

void InputCatcher::mouseMoveEvent(QMouseEvent* event) {
  if (button_ != Qt::NoButton && !is_drag_ &&
      (event->position() - start_).manhattanLength() >=
          QGuiApplication::styleHints()->startDragDistance()) {
    is_drag_ = true;
    Catch(event->modifiers(), ButtonName(button_) + "+Drag");
  }
}

void InputCatcher::mouseReleaseEvent(QMouseEvent* event) {
  if (event->button() != button_) {
    return;
  }
  button_ = Qt::NoButton;
  if (!is_drag_) {
    Catch(event->modifiers(),
          ButtonName(event->button()) + (is_double_click_ ? "+DoubleClick" : "+Click"));
  }
}

void InputCatcher::mouseDoubleClickEvent(QMouseEvent* /*event*/) {
  // Comes after the second press.
  is_double_click_ = true;
}

void InputCatcher::mouseUngrabEvent() { button_ = Qt::NoButton; }

void InputCatcher::wheelEvent(QWheelEvent* event) {
  Qt::KeyboardModifiers held = event->modifiers();
  switch (ScrollInput::Instance().KindOf(*event)) {
    case ScrollKind::kPinch:
      // Some systems pretend that this key is held.
      Catch(held.setFlag(Qt::ControlModifier, false), "Pinch");
      break;
    case ScrollKind::kTwoFingers:
      Catch(held, "TwoFingers");
      break;
    case ScrollKind::kWheel:
      Catch(held, "Wheel");
      break;
  }
}

}  // namespace mulciber
