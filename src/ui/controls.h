#ifndef MULCIBER_UI_CONTROLS_H_
#define MULCIBER_UI_CONTROLS_H_

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtQmlIntegration>
#include <optional>
#include <string>
#include <string_view>

#include "core/input/input_map.h"
#include "core/input/scrolling.h"
#include "tool_tips.h"

namespace mulciber {

// The names of Qt's held keys and buttons in the table of inputs.
std::string WithHeldKeys(Qt::KeyboardModifiers held, std::string_view input);
std::string ButtonName(Qt::MouseButton button);

// The table of inputs and actions, for QML and for the viewport. Turns Qt's events into the names
// of inputs that the table uses.
class Controls : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  // The actions that happen once, rather than for as long as a button is held: those for
  // Viewport::trigger, and those that the window does itself.
  Q_PROPERTY(QStringList viewActions READ viewActions CONSTANT)
  Q_PROPERTY(QStringList windowActions READ windowActions CONSTANT)
  // The list of keyboard shortcuts for each action, except those that are only for a mesh.
  Q_PROPERTY(QVariantMap shortcuts READ shortcuts NOTIFY shortcutsChanged)
  // The same while a mesh is edited: its actions take keys from the others.
  Q_PROPERTY(QVariantMap meshShortcuts READ meshShortcuts NOTIFY shortcutsChanged)
  // One input of each action in words, for menus and tooltips. Empty if it has none.
  Q_PROPERTY(QVariantMap inputTexts READ inputTexts NOTIFY shortcutsChanged)
  // What the buttons of the toolbar do. See ToolTips().
  Q_PROPERTY(QVariantMap toolTips READ toolTips CONSTANT)

 public:
  explicit Controls(QObject* parent = nullptr);

  static QStringList viewActions();
  static QStringList windowActions();

  static QVariantMap shortcuts();
  static QVariantMap meshShortcuts();
  static QVariantMap inputTexts();
  static QVariantMap toolTips() { return ToolTips(); }

  // Text for a tooltip, such as "Move (W)".
  Q_INVOKABLE static QString withInput(const QString& text, const QString& input);

  // An input in words, in the way of this system, such as "Ctrl+Shift+left drag".
  static QString Describe(std::string_view input);
  static System CurrentSystem();

  // How a click in a list selects, with the keys that are held now.
  Q_INVOKABLE static QString clickAction();

  static std::optional<std::string_view> ActionForClick(Qt::MouseButton button,
                                                        Qt::KeyboardModifiers held,
                                                        bool is_editing_mesh = false);
  static std::optional<std::string_view> ActionForDoubleClick(Qt::MouseButton button,
                                                              Qt::KeyboardModifiers held,
                                                              bool is_editing_mesh = false);
  // True for the button that selects, which also drags handles. There always is one.
  static bool IsHandleButton(Qt::MouseButton button);
  // True while a key for turning snapping off is held.
  static bool IsSnappingOff(Qt::KeyboardModifiers held);
  static std::optional<std::string_view> ActionForDrag(Qt::MouseButton button,
                                                       Qt::KeyboardModifiers held,
                                                       bool is_brushing = false);
  static std::optional<std::string_view> ActionForScrolling(ScrollKind kind,
                                                            Qt::KeyboardModifiers held,
                                                            bool is_brushing = false);
  static std::optional<std::string_view> ActionForPinch(Qt::KeyboardModifiers held);

 signals:
  void shortcutsChanged();
};

}  // namespace mulciber

#endif  // MULCIBER_UI_CONTROLS_H_
