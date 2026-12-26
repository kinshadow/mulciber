#ifndef MULCIBER_TESTS_UPDATE_TEST_SERVER_H_
#define MULCIBER_TESTS_UPDATE_TEST_SERVER_H_

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

namespace mulciber {

// A web server on this computer, with a few files. Remembers everything it was asked.
class TestServer {
 public:
  struct Answer {
    QByteArray body = {};
    qint64 claimed_size = -1;  // Says that it is this long, but then sends only the body.
    bool stays_open = false;   // Sends the body, but never the end.
    bool is_silent = false;    // Never answers.
    QByteArray redirect = {};  // Another path to look at.
  };

  TestServer() {
    if (!server_.listen(QHostAddress::LocalHost)) {
      qFatal("can't start a server for the tests");
    }
    QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this] {
      QTcpSocket* socket = server_.nextPendingConnection();
      QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
      QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] { Reply(socket); });
    });
  }

  QUrl url(const QString& path) const {
    return QUrl(QString("http://127.0.0.1:%1%2").arg(server_.serverPort()).arg(path));
  }
  void Stop() { server_.close(); }

  QHash<QString, Answer> files;
  QList<QByteArray> requests;  // With their headers.

 private:
  void Reply(QTcpSocket* socket) {
    const QByteArray request = socket->property("request").toByteArray() + socket->readAll();
    socket->setProperty("request", request);
    if (!request.contains("\r\n\r\n")) {
      return;
    }
    socket->setProperty("request", QByteArray());
    requests.append(request);
    const QString path = QString::fromLatin1(request.split(' ').value(1));
    const auto file = files.constFind(path);
    if (file == files.constEnd()) {
      socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\nNot found");
      return;
    }
    if (file->is_silent) {
      return;
    }
    if (!file->redirect.isEmpty()) {
      socket->write("HTTP/1.1 302 Found\r\nContent-Length: 0\r\nLocation: " + file->redirect +
                    "\r\n\r\n");
      return;
    }
    const qint64 size = file->claimed_size >= 0 ? file->claimed_size
                                                : file->body.size() + (file->stays_open ? 1000 : 0);
    socket->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(size) + "\r\n\r\n" +
                  file->body);
    if (file->claimed_size >= 0) {
      socket->disconnectFromHost();
    }
  }

  QTcpServer server_;
};

}  // namespace mulciber

#endif  // MULCIBER_TESTS_UPDATE_TEST_SERVER_H_
