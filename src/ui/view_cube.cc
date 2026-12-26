#include "view_cube.h"

#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <QStyleHints>
#include <QTransform>
#include <algorithm>
#include <numbers>
#include <utility>

namespace mulciber {
namespace {

QString NameOf(const CubeSpot& face) {
  if (face.x != 0) {
    return face.x > 0 ? ViewCube::tr("Right") : ViewCube::tr("Left");
  }
  if (face.y != 0) {
    return face.y > 0 ? ViewCube::tr("Back") : ViewCube::tr("Front");
  }
  return face.z > 0 ? ViewCube::tr("Top") : ViewCube::tr("Bottom");
}

QPolygonF ToPolygon(const CubeArea& area) {
  QPolygonF result;
  for (const ViewPoint& corner : area.corners) {
    result.append(QPointF(corner.x, corner.y));
  }
  return result;
}

}  // namespace

ViewCube::ViewCube(QQuickItem* parent) : QQuickPaintedItem(parent) {
  setAcceptedMouseButtons(Qt::LeftButton);
  setAcceptHoverEvents(true);
  setAntialiasing(true);
  connect(this, &ViewCube::colorsChanged, this, [this] { update(); });
}

void ViewCube::setView(Viewport* view) {
  if (view == view_) {
    return;
  }
  if (view_) {
    disconnect(view_, nullptr, this, nullptr);
  }
  view_ = view;
  if (view_) {
    connect(view_, &Viewport::cameraChanged, this, [this] { update(); });
  }
  update();
  emit viewChanged();
}

double ViewCube::Scale() const { return std::min(width(), height()) / 2 / (kCubeRadius + 0.05); }

void ViewCube::paint(QPainter* painter) {
  if (!view_) {
    return;
  }
  const double scale = Scale();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->translate(width() / 2, height() / 2);
  painter->scale(scale, scale);
  QPen outline(text_color_, 1);
  outline.setCosmetic(true);
  outline.setJoinStyle(Qt::RoundJoin);

  const Camera& camera = view_->camera();
  for (const CubeArea& face : CubeFaces(camera)) {
    painter->setPen(outline);
    // The sides differ a little, so that the edges are easy to see.
    painter->setBrush(face.face.z != 0 ? face_color_
                                       : face_color_.darker(face.face.x != 0 ? 118 : 108));
    painter->drawPolygon(ToPolygon(face));
  }
  if (hovered_) {
    painter->setPen(Qt::NoPen);
    QColor color = highlight_color_;
    color.setAlphaF(0.6F);
    painter->setBrush(color);
    for (const CubeArea& area : CubeAreasOf(camera, *hovered_)) {
      painter->drawPolygon(ToPolygon(area));
    }
  }

  // Each text is laid out on a square, which then goes where the face is.
  constexpr double kSide = 100;
  constexpr double kTextWidth = 84;
  painter->setPen(text_color_);
  for (const CubeArea& face : CubeFaces(camera)) {
    const QPolygonF square({{0, 0}, {kSide, 0}, {kSide, kSide}, {0, kSide}});
    QTransform transform;
    if (!QTransform::quadToQuad(square, ToPolygon(face), transform)) {
      continue;
    }
    painter->save();
    painter->setTransform(transform, true);
    const QString name = NameOf(face.face);
    QFont font = painter->font();
    font.setPixelSize(30);
    const double text_width = QFontMetricsF(font).horizontalAdvance(name);
    font.setPixelSize(static_cast<int>(30 * std::min(1.0, kTextWidth / std::max(text_width, 1.0))));
    painter->setFont(font);
    painter->drawText(QRectF(0, 0, kSide, kSide), Qt::AlignCenter, name);
    painter->restore();
  }
}

std::optional<CubeSpot> ViewCube::SpotAt(const QPointF& position) const {
  if (!view_) {
    return std::nullopt;
  }
  return CubeSpotAt(view_->camera(), {(position.x() - width() / 2) / Scale(),
                                      (position.y() - height() / 2) / Scale()});
}

void ViewCube::SetHovered(std::optional<CubeSpot> spot) {
  if (spot != hovered_) {
    hovered_ = spot;
    update();
  }
}

void ViewCube::mousePressEvent(QMouseEvent* event) {
  const std::optional<CubeSpot> spot = SpotAt(event->position());
  if (!spot) {
    // Beside the cube, the viewport gets it.
    event->ignore();
    return;
  }
  // A number that was being typed is finished first, as for a press in the viewport.
  view_->forceActiveFocus(Qt::MouseFocusReason);
  SetHovered(spot);
  press_ = {*spot, event->position(), event->position(), view_->OrbitCenterNow()};
}

void ViewCube::mouseMoveEvent(QMouseEvent* event) {
  if (!press_ || !view_) {
    return;
  }
  if (!press_->is_drag && (event->position() - press_->start).manhattanLength() <
                              QGuiApplication::styleHints()->startDragDistance()) {
    return;
  }
  press_->is_drag = true;
  SetHovered(std::nullopt);
  // The front of the cube stays under the pointer.
  const QPointF degrees = (event->position() - press_->position) / Scale() * 180 / std::numbers::pi;
  press_->position = event->position();
  view_->Orbit(-degrees.x(), degrees.y(), press_->pivot);
}

void ViewCube::mouseReleaseEvent(QMouseEvent* event) {
  const std::optional<Press> press = std::exchange(press_, std::nullopt);
  if (press && !press->is_drag && view_) {
    view_->TurnTo(press->spot, press->pivot);
  }
  SetHovered(SpotAt(event->position()));
}

void ViewCube::mouseUngrabEvent() {
  press_.reset();
  SetHovered(std::nullopt);
}

void ViewCube::hoverMoveEvent(QHoverEvent* event) {
  if (!press_) {
    SetHovered(SpotAt(event->position()));
  }
}

void ViewCube::hoverLeaveEvent(QHoverEvent* event) {
  Q_UNUSED(event)
  if (!press_) {
    SetHovered(std::nullopt);
  }
}

}  // namespace mulciber
