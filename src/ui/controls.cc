#include "controls.h"

#include <QGuiApplication>
#include <algorithm>
#include <string>

#include "core/input/input_map.h"
#include "user_settings.h"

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

std::string ButtonName(Qt::MouseButton button) {
  switch (button) {
    case Qt::LeftButton:
      return "Left";
    case Qt::RightButton:
      return "Right";
    case Qt::MiddleButton:
      return "Middle";
    case Qt::BackButton:
      return "Back";
    case Qt::ForwardButton:
      return "Forward";
    default:
      return "Unknown";
  }
}

const InputMap& Map() { return UserSettings::Instance().input_map(); }

}  // namespace

Controls::Controls(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::inputsChanged, this,
          &Controls::shortcutsChanged);
}

QStringList Controls::viewActions() {
  QStringList result;
  for (const std::string_view id : {action::kOrbitLeft,
                                    action::kOrbitRight,
                                    action::kOrbitUp,
                                    action::kOrbitDown,
                                    action::kPanLeft,
                                    action::kPanRight,
                                    action::kPanUp,
                                    action::kPanDown,
                                    action::kZoomIn,
                                    action::kZoomOut,
                                    action::kZoomToFit,
                                    action::kZoomToSelection,
                                    action::kSelectAll,
                                    action::kClearSelection,
                                    action::kFront,
                                    action::kBack,
                                    action::kRight,
                                    action::kLeft,
                                    action::kTop,
                                    action::kBottom,
                                    action::kIsometric,
                                    action::kSwitchProjection,
                                    action::kShaded,
                                    action::kEdges,
                                    action::kWireframe,
                                    action::kXray,
                                    action::kMoveTool,
                                    action::kRotateTool,
                                    action::kScaleTool,
                                    action::kSettle,
                                    action::kMirrorX,
                                    action::kMirrorY,
                                    action::kMirrorZ,
                                    action::kNudgeLeft,
                                    action::kNudgeRight,
                                    action::kNudgeBack,
                                    action::kNudgeFront,
                                    action::kNudgeUp,
                                    action::kNudgeDown,
                                    action::kNudgeLeftSmall,
                                    action::kNudgeRightSmall,
                                    action::kNudgeBackSmall,
                                    action::kNudgeFrontSmall,
                                    action::kNudgeUpSmall,
                                    action::kNudgeDownSmall,
                                    action::kDuplicate,
                                    action::kDelete,
                                    action::kLayFace,
                                    action::kSwitchAxes,
                                    action::kPlacePivot,
                                    action::kCut,
                                    action::kCopy,
                                    action::kPaste,
                                    action::kMerge,
                                    action::kSubtract,
                                    action::kIntersect,
                                    action::kSplit,
                                    action::kGroup,
                                    action::kUngroup,
                                    action::kSeparate,
                                    action::kRename,
                                    action::kMoveUp,
                                    action::kMoveDown,
                                    action::kLock,
                                    action::kUnlockAll,
                                    action::kHide,
                                    action::kShowAll,
                                    action::kIsolate,
                                    action::kInsertBox,
                                    action::kInsertCylinder,
                                    action::kInsertCone,
                                    action::kInsertPyramid,
                                    action::kInsertSphere,
                                    action::kInsertWedge,
                                    action::kInsertPrism,
                                    action::kInsertTetrahedron,
                                    action::kInsertTorus,
                                    action::kInsertTube}) {
    result.append(QString::fromLatin1(id.data(), static_cast<qsizetype>(id.size())));
  }
  return result;
}

QVariantMap Controls::shortcuts() {
  QVariantMap result;
  for (const QString& action : viewActions()) {
    QVariantList inputs;
    for (const std::string& input : Map().InputsFor(action.toStdString())) {
      inputs.append(QString::fromStdString(input));
    }
    result.insert(action, inputs);
  }
  return result;
}

QString Controls::clickAction() {
  const auto action = ActionForClick(Qt::LeftButton, QGuiApplication::keyboardModifiers());
  return action ? QString::fromLatin1(action->data(), static_cast<qsizetype>(action->size()))
                : QString();
}

std::optional<std::string_view> Controls::ActionForClick(Qt::MouseButton button,
                                                         Qt::KeyboardModifiers held) {
  return Map().ActionFor(WithHeldKeys(held, ButtonName(button) + "+Click"));
}

bool Controls::IsSnappingOff(Qt::KeyboardModifiers held) {
  const std::vector<std::string> keys = Map().InputsFor(action::kWithoutSnapping);
  return std::ranges::any_of(keys, [held](const std::string& key) {
    return (key == "Ctrl" && held.testFlag(Qt::ControlModifier)) ||
           (key == "Shift" && held.testFlag(Qt::ShiftModifier)) ||
           (key == "Alt" && held.testFlag(Qt::AltModifier));
  });
}

std::optional<std::string_view> Controls::ActionForDrag(Qt::MouseButton button,
                                                        Qt::KeyboardModifiers held) {
  return Map().ActionFor(WithHeldKeys(held, ButtonName(button) + "+Drag"));
}

std::optional<std::string_view> Controls::ActionForScrolling(ScrollKind kind,
                                                             Qt::KeyboardModifiers held) {
  switch (kind) {
    case ScrollKind::kPinch:
      // Some systems pretend that this key is held.
      return ActionForPinch(held & ~Qt::KeyboardModifiers(Qt::ControlModifier));
    case ScrollKind::kTwoFingers:
      return Map().ActionFor(WithHeldKeys(held, "TwoFingers"));
    case ScrollKind::kWheel:
      break;
  }
  return Map().ActionFor(WithHeldKeys(held, "Wheel"));
}

std::optional<std::string_view> Controls::ActionForPinch(Qt::KeyboardModifiers held) {
  return Map().ActionFor(WithHeldKeys(held, "Pinch"));
}

}  // namespace mulciber
