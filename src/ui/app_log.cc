#include "app_log.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJSEngine>
#include <QLoggingCategory>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QSysInfo>

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcApp, "mulciber.app")

QtMessageHandler previous_handler = nullptr;

const char* NameOf(QtMsgType type) {
  switch (type) {
    case QtDebugMsg:
      return "debug";
    case QtInfoMsg:
      return "info";
    case QtWarningMsg:
      return "warning";
    case QtCriticalMsg:
      return "error";
    case QtFatalMsg:
      return "fatal";
  }
  return "";
}

}  // namespace

AppLog& AppLog::Instance() {
  // Never destroyed, since something may be reported until the very end.
  static auto* const instance = new AppLog;
  return *instance;
}

AppLog* AppLog::create(QQmlEngine* /*qml_engine*/, QJSEngine* /*js_engine*/) {
  QJSEngine::setObjectOwnership(&Instance(), QJSEngine::CppOwnership);
  return &Instance();
}

void AppLog::Start() {
  constexpr qint64 kMaxSize = 1 << 20;
  Start(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/logs", kMaxSize);
  qCInfo(lcApp).noquote() << "Mulciber" << QCoreApplication::applicationVersion() << "with Qt"
                          << qVersion() << "on" << QSysInfo::prettyProductName()
                          << QSysInfo::currentCpuArchitecture();
}

void AppLog::Start(const QString& folder, qint64 max_size) {
  {
    const QMutexLocker lock(&mutex_);
    max_size_ = max_size;
    file_.setFileName(QDir(folder).filePath("mulciber.log"));
    if (!QDir().mkpath(folder) || !OpenFile()) {
      return;
    }
  }
  previous_handler = qInstallMessageHandler(Handle);
}

void AppLog::Stop() {
  qInstallMessageHandler(previous_handler);
  const QMutexLocker lock(&mutex_);
  file_.close();
}

QUrl AppLog::file() const {
  const QMutexLocker lock(&mutex_);
  return file_.isOpen() ? QUrl::fromLocalFile(file_.fileName()) : QUrl();
}

bool AppLog::OpenFile() { return file_.open(QIODevice::WriteOnly | QIODevice::Append); }

void AppLog::Handle(QtMsgType type, const QMessageLogContext& context, const QString& message) {
  Instance().Write(type, context.category, message);
  if (previous_handler != nullptr) {
    previous_handler(type, context, message);
  }
}

void AppLog::Write(QtMsgType type, const char* category, const QString& message) {
  const QByteArray line = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs).toUtf8() +
                          ' ' + NameOf(type) + ' ' + category + ": " + message.toUtf8() + '\n';
  const QMutexLocker lock(&mutex_);
  if (file_.isOpen() && file_.size() + line.size() > max_size_) {
    const QString name = file_.fileName();
    file_.close();
    QFile::remove(name + ".old");
    QFile::rename(name, name + ".old");
    file_.setFileName(name);
    OpenFile();
  }
  if (file_.isOpen()) {
    file_.write(line);
    file_.flush();  // The app may be about to crash.
  }
}

}  // namespace mulciber
