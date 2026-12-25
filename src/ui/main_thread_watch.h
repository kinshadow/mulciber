#ifndef MULCIBER_UI_MAIN_THREAD_WATCH_H_
#define MULCIBER_UI_MAIN_THREAD_WATCH_H_

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

namespace mulciber {

// Writes a warning whenever the thread that it lives on was busy for so long that the user could
// notice (PE6). For debug builds.
class MainThreadWatch : public QObject {
  Q_OBJECT

 public:
  static constexpr int kLimitMs = 100;

  explicit MainThreadWatch(QObject* parent = nullptr);

 private:
  void Check();

  QTimer timer_;
  QElapsedTimer since_last_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_MAIN_THREAD_WATCH_H_
