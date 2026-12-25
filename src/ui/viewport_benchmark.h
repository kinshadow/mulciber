#ifndef MULCIBER_UI_VIEWPORT_BENCHMARK_H_
#define MULCIBER_UI_VIEWPORT_BENCHMARK_H_

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <vector>

#include "viewport.h"

namespace mulciber {

// Measures how fast the viewport draws, by turning the camera for a few seconds (PE4).
class ViewportBenchmark : public QObject {
  Q_OBJECT
  QML_ELEMENT
  // The result in words, or empty until the benchmark has finished.
  Q_PROPERTY(QString report READ report NOTIFY finished)

 public:
  using QObject::QObject;

  QString report() const { return report_; }

  // `viewport` must be in a window. Prints the report as well.
  Q_INVOKABLE void start(mulciber::Viewport* viewport);

 signals:
  void finished();

 private:
  void OnFrame();
  void Finish();

  QPointer<Viewport> viewport_;
  QElapsedTimer timer_;
  std::vector<double> frame_ends_ms_;
  QString report_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_VIEWPORT_BENCHMARK_H_
