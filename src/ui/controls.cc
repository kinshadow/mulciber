#include "controls.h"

#include <QInputDevice>
#include <QWheelEvent>
#include <string>

namespace mulciber {
namespace {

std::string WithHeldKeys(Qt::KeyboardModifiers held, std::string_view input) {
  std::string result;
  if (held.testFlag(Qt::ControlModifier)) {
    result += "Ctrl+";
  }
  if (held.testFlag(Qt::ShiftModifier)) {
    result += "Shift+";
  }
  if (held.testFlag(Qt::AltModifier)) {
    result += "Alt+";
  }
  return result.append(input);
}

}  // namespace

const InputMap& Controls::Map() {
  static const InputMap map;
  return map;
}

QStringList Controls::viewActions() {
  QStringList result;
  for (const std::string_view id :
       {action::kOrbitLeft, action::kOrbitRight, action::kOrbitUp, action::kOrbitDown,
        action::kPanLeft, action::kPanRight, action::kPanUp, action::kPanDown, action::kZoomIn,
        action::kZoomOut, action::kZoomToFit, action::kFront, action::kBack, action::kRight,
        action::kLeft, action::kTop, action::kBottom, action::kIsometric}) {
    result.append(QString::fromLatin1(id.data(), static_cast<qsizetype>(id.size())));
  }
  return result;
}

QVariantList Controls::shortcuts(const QString& action) {
  QVariantList result;
  for (const std::string& input : Map().InputsFor(action.toStdString())) {
    result.append(QString::fromStdString(input));
  }
  return result;
}

std::optional<std::string_view> Controls::ActionForDrag(Qt::MouseButton button,
                                                        Qt::KeyboardModifiers held) {
  std::string_view name;
  switch (button) {
    case Qt::LeftButton:
      name = "Left+Drag";
      break;
    case Qt::RightButton:
      name = "Right+Drag";
      break;
    case Qt::MiddleButton:
      name = "Middle+Drag";
      break;
    case Qt::BackButton:
      name = "Back+Drag";
      break;
    case Qt::ForwardButton:
      name = "Forward+Drag";
      break;
    default:
      return std::nullopt;
  }
  return Map().ActionFor(WithHeldKeys(held, name));
}

std::optional<std::string_view> Controls::ActionForWheel(const QWheelEvent& event) {
  return Map().ActionFor(
      WithHeldKeys(event.modifiers(), IsTrackpad(event) ? "TwoFingers" : "Wheel"));
}

std::optional<std::string_view> Controls::ActionForPinch(Qt::KeyboardModifiers held) {
  return Map().ActionFor(WithHeldKeys(held, "Pinch"));
}

bool Controls::IsTrackpad(const QWheelEvent& event) {
  return event.device() != nullptr && event.device()->type() == QInputDevice::DeviceType::TouchPad;
}

}  // namespace mulciber
