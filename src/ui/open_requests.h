#ifndef MULCIBER_UI_OPEN_REQUESTS_H_
#define MULCIBER_UI_OPEN_REQUESTS_H_

#include <QList>
#include <QObject>
#include <QUrl>
#include <QtQmlIntegration>

class QJSEngine;
class QQmlEngine;

namespace mulciber {

// Files that a running app is asked to open, such as after a double click in the file manager. On
// macOS, the system does that. Elsewhere, another start of the app does. See RunningApp.
class OpenRequests : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON

 public:
  // Needs an application, which owns it. Keeps what is asked for until start().
  static OpenRequests& Instance();
  static OpenRequests* create(QQmlEngine* qml_engine, QJSEngine* js_engine);

  // From now on, emits requested(), and at once for files that were asked for before.
  Q_INVOKABLE void start();

  // As if the system asked for it.
  void Ask(const QUrl& file);

  bool eventFilter(QObject* watched, QEvent* event) override;

 signals:
  void requested(const QUrl& file);

 private:
  explicit OpenRequests(QObject* parent);

  bool started_ = false;
  QList<QUrl> pending_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_OPEN_REQUESTS_H_
