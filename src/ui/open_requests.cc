#include "open_requests.h"

#include <QCoreApplication>
#include <QFileOpenEvent>
#include <QJSEngine>
#include <utility>

namespace mulciber {

OpenRequests::OpenRequests(QObject* parent) : QObject(parent) { parent->installEventFilter(this); }

OpenRequests& OpenRequests::Instance() {
  static auto* const instance = new OpenRequests(QCoreApplication::instance());
  return *instance;
}

OpenRequests* OpenRequests::create(QQmlEngine* /*qml_engine*/, QJSEngine* /*js_engine*/) {
  OpenRequests* const instance = &Instance();
  QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
  return instance;
}

void OpenRequests::start() {
  started_ = true;
  if (const QUrl file = std::exchange(pending_, {}); !file.isEmpty()) {
    emit requested(file);
  }
}

bool OpenRequests::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() != QEvent::FileOpen) {
    return QObject::eventFilter(watched, event);
  }
  const QUrl file = static_cast<QFileOpenEvent*>(event)->url();
  if (started_) {
    emit requested(file);
  } else {
    pending_ = file;
  }
  return true;
}

}  // namespace mulciber
