#include "viewport.h"

#include <algorithm>
#include <memory>

namespace mulciber {
namespace {

constexpr double kPlateSizeMm = 256;

}  // namespace

Viewport::Viewport(QQuickItem* parent) : QQuickRhiItem(parent) {
  camera_.FitTo(
      {{-kPlateSizeMm / 2, -kPlateSizeMm / 2, 0}, {kPlateSizeMm / 2, kPlateSizeMm / 2, 0}}, 1.5);
  setSampleCount(4);
  connect(this, &Viewport::colorsChanged, this, &QQuickItem::update);
}

void Viewport::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &QQuickItem::update);
  }
  update();
  emit documentChanged();
}

void Viewport::setAzimuth(double degrees) {
  if (degrees == camera_.azimuth_degrees) {
    return;
  }
  camera_.azimuth_degrees = degrees;
  update();
  emit azimuthChanged();
}

void Viewport::zoomToFit() {
  constexpr double kHalf = kPlateSizeMm / 2;
  const Bounds plate{{-kHalf, -kHalf, 0}, {kHalf, kHalf, 0}};
  const auto objects = document_ ? document_->scene()->WorldBounds() : std::nullopt;
  camera_.FitTo(objects.value_or(plate), width() / std::max(height(), 1.0));
  update();
}

ViewportFrame Viewport::frame() const {
  return {document_ ? document_->scene() : std::make_shared<const Scene>(),
          camera_,
          kPlateSizeMm,
          background_color_,
          grid_color_,
          object_color_};
}

QQuickRhiItemRenderer* Viewport::createRenderer() {
  // Qt takes ownership.
  return CreateViewportRenderer().release();
}

}  // namespace mulciber
