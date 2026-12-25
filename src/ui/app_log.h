#ifndef MULCIBER_UI_APP_LOG_H_
#define MULCIBER_UI_APP_LOG_H_

#include <QFile>
#include <QMessageLogContext>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration>

class QJSEngine;
class QQmlEngine;

namespace mulciber {

// Keeps what the app and Qt report in a file, which users can attach when they report a problem.
// Never write the names or contents of the user's files to it.
class AppLog : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  // Empty if there is none.
  Q_PROPERTY(QUrl file READ file CONSTANT)

 public:
  static AppLog& Instance();
  static AppLog* create(QQmlEngine* qml_engine, QJSEngine* js_engine);

  // Messages also go where they went before. If the file can't be written, only there. Needs a
  // QCoreApplication. Call it once.
  void Start();
  // For tests. When the file reaches `max_size` in bytes, it becomes the old one, and a new one is
  // started. So at most twice as much is kept.
  void Start(const QString& folder, qint64 max_size);
  void Stop();

  QUrl file() const;

 private:
  AppLog() = default;

  static void Handle(QtMsgType type, const QMessageLogContext& context, const QString& message);
  void Write(QtMsgType type, const char* category, const QString& message);
  bool OpenFile();

  mutable QMutex mutex_;  // For everything below, since any thread may report something.
  QFile file_;
  qint64 max_size_ = 0;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_APP_LOG_H_
