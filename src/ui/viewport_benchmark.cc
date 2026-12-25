#include "viewport_benchmark.h"

#include <QLocale>
#include <QQuickWindow>
#include <algorithm>
#include <cstddef>
#include <iostream>

namespace mulciber {
namespace {

// The first frames include uploading the mesh.
constexpr double kWarmUpMs = 1000;
constexpr double kMeasureMs = 5000;
constexpr double kDegreesPerMs = 0.06;

}  // namespace

void ViewportBenchmark::start(Viewport* viewport) {
  if (viewport == nullptr || viewport->window() == nullptr) {
    return;
  }
  viewport_ = viewport;
  frame_ends_ms_.clear();
  // Emitted on the drawing thread, so this arrives here as a queued call.
  connect(viewport->window(), &QQuickWindow::frameSwapped, this, &ViewportBenchmark::OnFrame,
          Qt::QueuedConnection);
  timer_.invalidate();
  viewport->update();
}

void ViewportBenchmark::OnFrame() {
  if (!viewport_) {
    return;
  }
  if (!timer_.isValid()) {
    timer_.start();
  }
  const double now_ms = static_cast<double>(timer_.nsecsElapsed()) / 1e6;
  if (now_ms >= kWarmUpMs) {
    frame_ends_ms_.push_back(now_ms);
  }
  if (now_ms >= kWarmUpMs + kMeasureMs && frame_ends_ms_.size() >= 2) {
    Finish();
    return;
  }
  viewport_->setAzimuth(now_ms * kDegreesPerMs);
}

void ViewportBenchmark::Finish() {
  disconnect(viewport_->window(), nullptr, this, nullptr);

  std::vector<double> durations_ms;
  for (std::size_t i = 1; i < frame_ends_ms_.size(); ++i) {
    durations_ms.push_back(frame_ends_ms_[i] - frame_ends_ms_[i - 1]);
  }
  std::ranges::sort(durations_ms);
  const double total_ms = frame_ends_ms_.back() - frame_ends_ms_.front();
  const double average = 1000 * static_cast<double>(durations_ms.size()) / total_ms;
  const double slow_ms = durations_ms[durations_ms.size() * 99 / 100];

  const QLocale locale;
  const QSizeF pixels = viewport_->size() * viewport_->window()->effectiveDevicePixelRatio();
  report_ = tr("%1 triangles at %2 × %3 pixels: %4 frames per second, slowest 1% took %5 ms. %6")
                .arg(locale.toString(viewport_->document()->triangleCount()),
                     locale.toString(qRound(pixels.width())),
                     locale.toString(qRound(pixels.height())), locale.toString(average, 'f', 1),
                     locale.toString(slow_ms, 'f', 1), GraphicsDeviceName(*viewport_->window()));
  std::cout << report_.toStdString() << '\n' << std::flush;
  emit finished();
}

}  // namespace mulciber
