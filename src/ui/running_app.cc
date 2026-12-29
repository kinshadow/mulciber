#include "running_app.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDeadlineTimer>
#include <QDir>
#include <QIODevice>
#include <QLocalSocket>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QThread>

#include "platform/running_mark.h"

Q_LOGGING_CATEGORY(lcRunning, "mulciber.running")

namespace mulciber {
namespace {

constexpr auto kStreamVersion = QDataStream::Qt_6_8;
constexpr char kTaken = '+';

QString SocketName(const QString& key) {
  const QByteArray hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256);
  const QString name = "mulciber-" + QString::fromLatin1(hash.toHex().first(24));
#ifdef Q_OS_WIN
  return name;
#else
  // This folder belongs to the user, other than the one for temporary files.
  const QString folder = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
  return folder.isEmpty() ? name : folder + "/" + name;
#endif
}

}  // namespace

RunningApp::RunningApp(const QString& folder, const QString& key)
    : name_(SocketName(key)), lock_(folder + "/" + name_.section('/', -1) + ".lock") {
  QDir().mkpath(folder);
  // Only free again when the other one has ended, however long it runs.
  lock_.setStaleLockTime(0);
  server_.setSocketOptions(QLocalServer::UserAccessOption);
  connect(&server_, &QLocalServer::newConnection, this, [this] {
    while (QLocalSocket* const socket = server_.nextPendingConnection()) {
      connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
      connect(socket, &QLocalSocket::readyRead, this, [this, socket] { Receive(socket); });
      Receive(socket);
    }
  });
}

bool RunningApp::HandOver(const QList<QUrl>& files, std::chrono::milliseconds patience) {
  if (!lock_.tryLock(0)) {
    // If the lock can't even be written, there may be no other one.
    if (lock_.error() == QLockFile::LockFailedError && Send(files, patience)) {
      return true;
    }
    qCWarning(lcRunning) << "the app that runs doesn't answer";
    return false;
  }
  // A crash may have left it.
  QLocalServer::removeServer(name_);
  if (!server_.listen(name_)) {
    qCWarning(lcRunning) << "can't be found by others, error" << server_.serverError();
  }
  return false;
}

void RunningApp::Stop() {
  server_.close();
  lock_.unlock();
}

bool RunningApp::Send(const QList<QUrl>& files, std::chrono::milliseconds patience) const {
  constexpr std::chrono::milliseconds kPause{50};
  const QDeadlineTimer deadline(patience);
  const auto left = [&deadline] { return static_cast<int>(deadline.remainingTime()); };
  QLocalSocket socket;
  // The other one may have started only just now, such as for the next of several files.
  while (true) {
    socket.connectToServer(name_);
    if (socket.waitForConnected(left())) {
      break;
    }
    if (deadline.hasExpired()) {
      return false;
    }
    QThread::sleep(kPause);
  }
  // Otherwise Windows only lets its button flash.
  LetOthersComeToFront();
  QDataStream stream(&socket);
  stream.setVersion(kStreamVersion);
  stream << files;
  socket.flush();
  while (socket.bytesAvailable() == 0) {
    if (!socket.waitForReadyRead(left())) {
      return false;
    }
  }
  char answer = 0;
  return socket.getChar(&answer) && answer == kTaken;
}

void RunningApp::Receive(QLocalSocket* socket) {
  // One that gave up waiting opens the files itself.
  if (socket->state() != QLocalSocket::ConnectedState) {
    return;
  }
  QDataStream stream(socket);
  stream.setVersion(kStreamVersion);
  stream.startTransaction();
  QList<QUrl> files;
  stream >> files;
  if (!stream.commitTransaction()) {
    return;  // The rest is still to come.
  }
  socket->putChar(kTaken);
  socket->flush();
  emit asked(files);
}

}  // namespace mulciber
