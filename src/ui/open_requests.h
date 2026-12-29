#ifndef MULCIBER_UI_OPEN_REQUESTS_H_
#define MULCIBER_UI_OPEN_REQUESTS_H_

#include <QList>
#include <QObject>
#include <QUrl>
#include <QtQmlIntegration>

class QJSEngine;
class QQmlEngine;

namespace mulciber {

// Files that the system asks a running app to open. Only macOS does that, such as after a double
// click in the Finder. Elsewhere, the app is started with the file on its command line.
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
