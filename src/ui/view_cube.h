#ifndef MULCIBER_UI_VIEW_CUBE_H_
#define MULCIBER_UI_VIEW_CUBE_H_

#include <QColor>
#include <QPointF>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QtQmlIntegration>
#include <optional>

#include "core/view/view_cube.h"
#include "viewport.h"

namespace mulciber {

// Tells QML tools what ViewCube is based on, since Qt doesn't register this type itself.
struct PaintedItemForeign {
  Q_GADGET
  QML_FOREIGN(QQuickPaintedItem)
  QML_ANONYMOUS
};

// Shows which way a viewport looks. A click on it turns the viewport there, and dragging it orbits.
class ViewCube : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::Viewport* view READ view WRITE setView NOTIFY viewChanged REQUIRED)
  Q_PROPERTY(QColor faceColor MEMBER face_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor textColor MEMBER text_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor highlightColor MEMBER highlight_color_ NOTIFY colorsChanged)

 public:
  explicit ViewCube(QQuickItem* parent = nullptr);

  Viewport* view() const { return view_; }
  void setView(Viewport* view);

  void paint(QPainter* painter) override;

 signals:
  void viewChanged();
  void colorsChanged();

 protected:
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseUngrabEvent() override;
  void hoverMoveEvent(QHoverEvent* event) override;
  void hoverLeaveEvent(QHoverEvent* event) override;

 private:
  struct Press {
    CubeSpot spot;
    QPointF start;
    QPointF position;
    Vec3d pivot;
    bool is_drag = false;
  };

  // Pixels for one unit of the cube.
  double Scale() const;
  std::optional<CubeSpot> SpotAt(const QPointF& position) const;
  void SetHovered(std::optional<CubeSpot> spot);

  QPointer<Viewport> view_;
  QColor face_color_ = Qt::lightGray;
  QColor text_color_ = Qt::black;
  QColor highlight_color_ = Qt::blue;
  std::optional<CubeSpot> hovered_;
  std::optional<Press> press_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_VIEW_CUBE_H_
