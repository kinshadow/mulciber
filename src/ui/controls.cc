#include "controls.h"

#include <QGuiApplication>
#include <QKeySequence>
#include <QOperatingSystemVersion>
#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "core/input/input_map.h"
#include "user_settings.h"

namespace mulciber {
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

namespace {

// The window does these itself, also without a viewport.
constexpr std::array kOfWindow = {action::kNew,
                                  action::kNewWindow,
                                  action::kOpenInNewWindow,
                                  action::kCloseWindow,
                                  action::kOpen,
                                  action::kOpenAgain,
                                  action::kAddFiles,
                                  action::kSave,
                                  action::kSaveAs,
                                  action::kExport,
                                  action::kExportSelection,
                                  action::kOpenInSlicer,
                                  action::kQuit,
                                  action::kUndo,
                                  action::kRedo,
                                  action::kSettings,
                                  action::kCustomizeControls,
                                  action::kPlugins,
                                  action::kCheckForUpdates,
                                  action::kShowLog,
                                  action::kAbout,
                                  action::kShowCube,
                                  action::kDarkForNow,
                                  action::kShowObjectList,
                                  action::kShowToolNames,
                                  action::kShowFaults,
                                  action::kRepairScripts,
                                  action::kPlateSettings,
                                  action::kGroundSettings};

bool IsOfWindow(std::string_view id) { return std::ranges::find(kOfWindow, id) != kOfWindow.end(); }

QString ToQString(std::string_view text) {
  return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

bool IsKey(std::string_view input) {
  return CanStart(input, ActionKind::kOnce) && !input.ends_with("Click");
}

const InputMap& Map() { return UserSettings::Instance().input_map(); }

// Of the tools of plugins, only those that have inputs.
std::vector<std::string_view> ActionsWithInputs() {
  std::vector<std::string_view> result;
  for (const ActionInfo& action : AllActions()) {
    result.push_back(action.id);
  }
  for (const auto& [action, inputs] : UserSettings::Instance().settings().controls.inputs) {
    if (IsPluginTool(action)) {
      result.emplace_back(action);
    }
  }
  return result;
}

QVariantMap Shortcuts(bool is_editing_mesh) {
  QVariantMap result;
  for (const std::string_view action : ActionsWithInputs()) {
    QVariantList inputs;
    if (KindOf(action) == ActionKind::kOnce) {
      for (const std::string& input : Map().InputsFor(action)) {
        if (IsKey(input) && Map().ActionFor(input, is_editing_mesh) == action) {
          inputs.append(QString::fromStdString(input));
        }
      }
    }
    result.insert(ToQString(action), inputs);
  }
  return result;
}

QVariantMap InputTexts() {
  QVariantMap result;
  for (const std::string_view action : ActionsWithInputs()) {
    const std::vector<std::string> inputs = Map().InputsFor(action);
    // A key is the quickest to read.
    const auto key = std::ranges::find_if(inputs, IsKey);
    const auto shown = key != inputs.end() ? key : inputs.begin();
    result.insert(ToQString(action),
                  shown != inputs.end() ? Controls::Describe(*shown) : QString());
  }
  return result;
}

struct Lists {
  InputMap map;  // What they were made from.
  QVariantMap shortcuts;
  QVariantMap mesh_shortcuts;
  QVariantMap input_texts;
};

// Every menu item and button reads these to find its own input, so they are made only once.
const Lists& CurrentLists() {
  const auto make = [] {
    return Lists{.map = Map(),
                 .shortcuts = Shortcuts(false),
                 .mesh_shortcuts = Shortcuts(true),
                 .input_texts = InputTexts()};
  };
  static Lists lists = make();
  if (lists.map != Map()) {
    lists = make();
  }
  return lists;
}

}  // namespace

Controls::Controls(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::inputsChanged, this,
          &Controls::shortcutsChanged);
}

QStringList Controls::viewActions() {
  QStringList result;
  for (const ActionInfo& action : AllActions()) {
    if (action.kind == ActionKind::kOnce && !IsOfWindow(action.id)) {
      result.append(ToQString(action.id));
    }
  }
  return result;
}

QStringList Controls::windowActions() {
  QStringList result;
  for (const std::string_view id : kOfWindow) {
    result.append(ToQString(id));
  }
  return result;
}

QVariantMap Controls::shortcuts() { return CurrentLists().shortcuts; }

QVariantMap Controls::meshShortcuts() { return CurrentLists().mesh_shortcuts; }

QVariantMap Controls::inputTexts() { return CurrentLists().input_texts; }

QString Controls::withInput(const QString& text, const QString& input) {
  return input.isEmpty() ? text : tr("%1 (%2)").arg(text, input);
}

QString Controls::Describe(std::string_view input) {
  struct Name {
    std::string_view end;
    QString name;
  };
  const std::array names = {
      Name{"Left+Click", tr("click")},
      Name{"Right+Click", tr("right click")},
      Name{"Middle+Click", tr("middle click")},
      Name{"Back+Click", tr("back button")},
      Name{"Forward+Click", tr("forward button")},
      Name{"Left+DoubleClick", tr("double click")},
      Name{"Right+DoubleClick", tr("double right click")},
      Name{"Middle+DoubleClick", tr("double middle click")},
      Name{"Back+DoubleClick", tr("double back button")},
      Name{"Forward+DoubleClick", tr("double forward button")},
      Name{"Left+Drag", tr("left drag")},
      Name{"Right+Drag", tr("right drag")},
      Name{"Middle+Drag", tr("middle drag")},
      Name{"Back+Drag", tr("drag with the back button")},
      Name{"Forward+Drag", tr("drag with the forward button")},
      Name{"Wheel", tr("wheel")},
      Name{"TwoFingers", tr("two fingers")},
      Name{"Pinch", tr("pinch")},
  };
  const auto as_keys = [](std::string_view keys) {
    return QKeySequence(ToQString(keys), QKeySequence::PortableText)
        .toString(QKeySequence::NativeText);
  };
  // Qt only knows held keys together with another one.
  const auto held = [&as_keys](std::string_view keys) {
    return as_keys(std::string(keys) + "A").chopped(1);
  };
  for (const Name& name : names) {
    if (input == name.end) {
      return name.name.at(0).toUpper() + name.name.mid(1);
    }
    if (input.ends_with(name.end) && input[input.size() - name.end.size() - 1] == '+') {
      return held(input.substr(0, input.size() - name.end.size())) + name.name;
    }
  }
  if (CanStart(input, ActionKind::kWhileHeld)) {
    QString text = held(std::string(input) + "+");
    if (text.endsWith('+')) {
      text.chop(1);
    }
    return tr("Hold %1").arg(text);
  }
  const QString text = as_keys(input);
  return text.isEmpty() ? ToQString(input) : text;
}

System Controls::CurrentSystem() {
  switch (QOperatingSystemVersion::currentType()) {
    case QOperatingSystemVersion::Windows:
      return System::kWindows;
    case QOperatingSystemVersion::MacOS:
      return System::kMacOs;
    default:
      return System::kLinux;
  }
}

QString Controls::clickAction() {
  const auto action = ActionForClick(Qt::LeftButton, QGuiApplication::keyboardModifiers());
  // In the list, a click always selects something, whatever the user has changed.
  return ToQString(action == action::kToggleSelected ? action::kToggleSelected : action::kSelect);
}

bool Controls::IsHandleButton(Qt::MouseButton button) {
  const std::vector<std::string> clicks = Map().InputsFor(action::kSelect);
  if (clicks.empty()) {
    return button == Qt::LeftButton;
  }
  const std::string name = ButtonName(button) + "+Click";
  return std::ranges::any_of(clicks,
                             [&name](const std::string& click) { return click.ends_with(name); });
}

std::optional<std::string_view> Controls::ActionForDoubleClick(Qt::MouseButton button,
                                                               Qt::KeyboardModifiers held,
                                                               bool is_editing_mesh) {
  return Map().ActionFor(WithHeldKeys(held, ButtonName(button) + "+DoubleClick"), is_editing_mesh);
}

std::optional<std::string_view> Controls::ActionForClick(Qt::MouseButton button,
                                                         Qt::KeyboardModifiers held,
                                                         bool is_editing_mesh) {
  return Map().ActionFor(WithHeldKeys(held, ButtonName(button) + "+Click"), is_editing_mesh);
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
                                                        Qt::KeyboardModifiers held,
                                                        bool is_brushing) {
  return Map().ActionFor(WithHeldKeys(held, ButtonName(button) + "+Drag"), is_brushing);
}

std::optional<std::string_view> Controls::ActionForScrolling(ScrollKind kind,
                                                             Qt::KeyboardModifiers held,
                                                             bool is_brushing) {
  switch (kind) {
    case ScrollKind::kPinch:
      // Some systems pretend that this key is held.
      return ActionForPinch(held & ~Qt::KeyboardModifiers(Qt::ControlModifier));
    case ScrollKind::kTwoFingers:
      return Map().ActionFor(WithHeldKeys(held, "TwoFingers"), is_brushing);
    case ScrollKind::kWheel:
      break;
  }
  return Map().ActionFor(WithHeldKeys(held, "Wheel"), is_brushing);
}

std::optional<std::string_view> Controls::ActionForPinch(Qt::KeyboardModifiers held) {
  return Map().ActionFor(WithHeldKeys(held, "Pinch"));
}

}  // namespace mulciber
