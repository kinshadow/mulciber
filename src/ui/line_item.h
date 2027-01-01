#ifndef MULCIBER_UI_LINE_ITEM_H_
#define MULCIBER_UI_LINE_ITEM_H_

#include <QColor>
#include <QList>
#include <QPointF>
#include <QQuickItem>
#include <QtQmlIntegration>

namespace mulciber {

// Shows a line through many places, and back to the first one. Has a rim of another color, so that
// it can be seen on everything.
class LineItem : public QQuickItem {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QList<QPointF> points READ points WRITE setPoints NOTIFY changed)
  Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)
  Q_PROPERTY(QColor rimColor READ rimColor WRITE setRimColor NOTIFY changed)

 public:
  explicit LineItem(QQuickItem* parent = nullptr);

  const QList<QPointF>& points() const { return points_; }
  void setPoints(const QList<QPointF>& points) { Change(points_, points); }
  const QColor& color() const { return color_; }
  void setColor(const QColor& color) { Change(color_, color); }
  const QColor& rimColor() const { return rim_color_; }
  void setRimColor(const QColor& color) { Change(rim_color_, color); }

 signals:
  void changed();

 protected:
  QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData* data) override;

 private:
  template <typename Value>
  void Change(Value& value, const Value& next) {
    if (value != next) {
      value = next;
      update();
      emit changed();
    }
  }

  QList<QPointF> points_;
  QColor color_;
  QColor rim_color_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_LINE_ITEM_H_
