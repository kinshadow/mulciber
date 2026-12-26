#ifndef MULCIBER_UI_INPUT_CATCHER_H_
#define MULCIBER_UI_INPUT_CATCHER_H_

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointF>
#include <QQuickItem>
#include <QString>
#include <QWheelEvent>
#include <QtQmlIntegration>

namespace mulciber {

// An area that tells what the user pressed or did in it, in the names of the table of inputs. Tab
// and Escape are left to the window, so that the keyboard can always leave.
class InputCatcher : public QQuickItem {
  Q_OBJECT
  QML_ELEMENT
  // Whether Ctrl, Shift or Alt alone counts.
  Q_PROPERTY(bool catchesHeldKeys MEMBER catches_held_keys_ NOTIFY catchesHeldKeysChanged)

 public:
  explicit InputCatcher(QQuickItem* parent = nullptr);

 signals:
  void catchesHeldKeysChanged();
  // Something was done that can be an input. A double click comes after its first click.
  void caught(const QString& input);
  // Something was done that can't be.
  void refused();

 protected:
  bool event(QEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void mouseUngrabEvent() override;
  void wheelEvent(QWheelEvent* event) override;

 private:
  void Catch(Qt::KeyboardModifiers held, const std::string& input);

  bool catches_held_keys_ = false;
  Qt::MouseButton button_ = Qt::NoButton;  // That is down.
  QPointF start_;
  bool is_drag_ = false;
  bool is_double_click_ = false;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_INPUT_CATCHER_H_
