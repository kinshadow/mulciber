#ifndef MULCIBER_UI_CONTROLS_H_
#define MULCIBER_UI_CONTROLS_H_

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtQmlIntegration>
#include <optional>
#include <string_view>

class QWheelEvent;

namespace mulciber {

// The table of inputs and actions, for QML and for the viewport. Turns Qt's events into the names
// of inputs that the table uses.
class Controls : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  // All actions that happen once, rather than for as long as a button is held.
  Q_PROPERTY(QStringList viewActions READ viewActions CONSTANT)
  // The list of shortcuts for each of them.
  Q_PROPERTY(QVariantMap shortcuts READ shortcuts NOTIFY shortcutsChanged)

 public:
  explicit Controls(QObject* parent = nullptr);

  static QStringList viewActions();

  static QVariantMap shortcuts();

  // The action for a click with the main button and the keys that are held now, or empty.
  Q_INVOKABLE static QString clickAction();

  static std::optional<std::string_view> ActionForClick(Qt::MouseButton button,
                                                        Qt::KeyboardModifiers held);
  // True while a key for turning snapping off is held.
  static bool IsSnappingOff(Qt::KeyboardModifiers held);
  static std::optional<std::string_view> ActionForDrag(Qt::MouseButton button,
                                                       Qt::KeyboardModifiers held);
  static std::optional<std::string_view> ActionForWheel(const QWheelEvent& event);
  static std::optional<std::string_view> ActionForPinch(Qt::KeyboardModifiers held);

  // True if the event comes from fingers on a trackpad, as far as the system tells.
  static bool IsTrackpad(const QWheelEvent& event);

 signals:
  void shortcutsChanged();
};

}  // namespace mulciber

#endif  // MULCIBER_UI_CONTROLS_H_
