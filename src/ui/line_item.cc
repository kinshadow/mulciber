#include "line_item.h"

#include <QSGFlatColorMaterial>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <array>
#include <cmath>
#include <memory>

namespace mulciber {
namespace {

constexpr int kCornersPerSide = 6;

// A strip along each side, as graphics cards don't draw wide lines.
std::unique_ptr<QSGGeometryNode> StripNode(const QList<QPointF>& points, double width,
                                           const QColor& color) {
  const auto count = static_cast<int>(points.size());
  auto geometry = std::make_unique<QSGGeometry>(QSGGeometry::defaultAttributes_Point2D(),
                                                count * kCornersPerSide);
  geometry->setDrawingMode(QSGGeometry::DrawTriangles);
  QSGGeometry::Point2D* corner = geometry->vertexDataAsPoint2D();
  for (int i = 0; i < count; ++i) {
    const QPointF from = points[i];
    const QPointF to = points[(i + 1) % count];
    const QPointF along = to - from;
    const double length = std::hypot(along.x(), along.y());
    // A little longer on both ends, so that there are no gaps where it bends.
    const QPointF forward = length > 0 ? along * (width / 2 / length) : QPointF();
    const QPointF aside(-forward.y(), forward.x());
    const std::array<QPointF, 4> ends = {from - forward - aside, from - forward + aside,
                                         to + forward - aside, to + forward + aside};
    for (const std::size_t k : {0U, 1U, 2U, 2U, 1U, 3U}) {
      corner->set(static_cast<float>(ends.at(k).x()), static_cast<float>(ends.at(k).y()));
      ++corner;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
  }
  auto material = std::make_unique<QSGFlatColorMaterial>();
  material->setColor(color);
  auto node = std::make_unique<QSGGeometryNode>();
  node->setGeometry(geometry.release());
  node->setMaterial(material.release());
  node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial | QSGNode::OwnedByParent);
  return node;
}

}  // namespace

LineItem::LineItem(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

QSGNode* LineItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData* /*data*/) {
  constexpr double kRimWidth = 4;
  constexpr double kWidth = 2;
  const std::unique_ptr<QSGNode> before(old);
  if (points_.size() < 2) {
    return nullptr;
  }
  auto node = std::make_unique<QSGNode>();
  node->appendChildNode(StripNode(points_, kRimWidth, rim_color_).release());
  node->appendChildNode(StripNode(points_, kWidth, color_).release());
  return node.release();
}

}  // namespace mulciber
