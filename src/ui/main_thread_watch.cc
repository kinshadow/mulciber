#include "main_thread_watch.h"

#include <QLoggingCategory>

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcResponse, "mulciber.response")

constexpr int kIntervalMs = 20;

}  // namespace

MainThreadWatch::MainThreadWatch(QObject* parent) : QObject(parent) {
  timer_.setTimerType(Qt::PreciseTimer);
  timer_.setInterval(kIntervalMs);
  connect(&timer_, &QTimer::timeout, this, &MainThreadWatch::Check);
  since_last_.start();
  timer_.start();
}

void MainThreadWatch::Check() {
  const qint64 busy = since_last_.restart() - kIntervalMs;
  if (busy > kLimitMs) {
    qCWarning(lcResponse).nospace() << "input had to wait for " << busy << " ms";
  }
}

}  // namespace mulciber
