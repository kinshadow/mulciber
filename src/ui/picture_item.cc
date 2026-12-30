#include "picture_item.h"

#include <QPainter>
#include <QQuickWindow>
#include <algorithm>
#include <cmath>

namespace mulciber {

PictureItem::PictureItem(QQuickItem* parent) : QQuickPaintedItem(parent) {}

void PictureItem::setImage(const QVariant& image) {
  const auto changed = image.value<QImage>();
  // It comes again with every change of its row.
  if (changed.cacheKey() == image_.cacheKey()) {
    return;
  }
  image_ = changed;
  update();
  emit imageChanged();
}

void PictureItem::paint(QPainter* painter) {
  if (image_.isNull()) {
    return;
  }
  // Scaling a picture down once with QImage looks better than while it is painted.
  const double side = std::min(width(), height());
  const double ratio = window() != nullptr ? window()->effectiveDevicePixelRatio() : 1;
  QImage scaled = image_.scaledToWidth(std::max(1, static_cast<int>(std::lround(side * ratio))),
                                       Qt::SmoothTransformation);
  scaled.setDevicePixelRatio(ratio);
  painter->drawImage(QPointF((width() - side) / 2, (height() - side) / 2), scaled);
}

}  // namespace mulciber
