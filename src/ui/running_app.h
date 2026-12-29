#ifndef MULCIBER_UI_RUNNING_APP_H_
#define MULCIBER_UI_RUNNING_APP_H_

#include <QList>
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>
#include <QUrl>
#include <chrono>
#include <memory>

class QLocalSocket;

namespace mulciber {

// Lets the app run only once. Windows and Linux start it again for each file that the user opens in
// the file manager. The later one hands its files to the one that runs, and ends. They talk through
// a local socket, which only this user can open, and never over the network.
class RunningApp : public QObject {
  Q_OBJECT

 public:
  // Apps with the same `key` find each other. `folder` is for a lock file.
  RunningApp(const QString& folder, const QString& key);

  // Returns true if another one runs and has taken `files`. An empty list asks for a new window.
  // Otherwise this is the one that runs from now on, or, if the other one doesn't answer in time,
  // one more.
  bool HandOver(const QList<QUrl>& files, std::chrono::milliseconds patience);

  // Takes no more files.
  void Stop();

 signals:
  void asked(const QList<QUrl>& files);

 private:
  bool Send(const QList<QUrl>& files, std::chrono::milliseconds patience) const;
  void Receive(QLocalSocket* socket);

  QString name_;  // Of the socket.
  QLockFile lock_;
  QLocalServer server_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_RUNNING_APP_H_
