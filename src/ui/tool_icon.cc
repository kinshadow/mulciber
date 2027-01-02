#include "tool_icon.h"

#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <string>
#include <string_view>

#include "core/input/input_map.h"

namespace mulciber {
namespace {

using Points = std::initializer_list<QPointF>;

// Draws on a square of 24 by 24, whatever its real size is.
class Sketch {
 public:
  enum class Fill { kNone, kLight, kFull };

  Sketch(QPainter& painter, const QColor& color, const QColor& accent)
      : painter_(painter), color_(color), accent_(accent) {}

  void Shape(const QPainterPath& path, Fill fill = Fill::kNone) {
    painter_.setPen(Pen(Qt::SolidLine));
    painter_.setBrush(BrushFor(fill));
    painter_.drawPath(path);
  }
  // Only the area, without lines.
  void Area(const QPainterPath& path, Fill fill) { painter_.fillPath(path, BrushFor(fill)); }
  void Dashed(const QPainterPath& path) {
    painter_.setPen(Pen(Qt::CustomDashLine));
    painter_.setBrush(Qt::NoBrush);
    painter_.drawPath(path);
  }

  void Polygon(Points points, Fill fill = Fill::kNone) { Shape(Closed(points), fill); }
  void Line(Points points) { Shape(Open(points)); }
  void Dot(const QPointF& middle, double radius) {
    painter_.setPen(Qt::NoPen);
    painter_.setBrush(color_);
    painter_.drawEllipse(middle, radius, radius);
  }
  // Only its head, which looks along `direction`.
  void ArrowHead(const QPointF& tip, const QPointF& direction) {
    constexpr double kLength = 3.6;
    const QPointF along = direction * (kLength / std::hypot(direction.x(), direction.y()));
    const QPointF across(-along.y() * 0.75, along.x() * 0.75);
    painter_.setPen(Qt::NoPen);
    painter_.setBrush(color_);
    painter_.drawPolygon(QPolygonF({tip, tip - along + across, tip - along - across}));
  }
  void Arrow(const QPointF& from, const QPointF& to) {
    const QPointF along = to - from;
    Line({from, to - along * (2.5 / std::hypot(along.x(), along.y()))});
    ArrowHead(to, along);
  }

  static QPainterPath Closed(Points points) {
    QPainterPath path = Open(points);
    path.closeSubpath();
    return path;
  }
  static QPainterPath Open(Points points) {
    QPainterPath path;
    path.addPolygon(QPolygonF(QList<QPointF>(points)));
    return path;
  }
  static QPainterPath Rectangle(double x, double y, double width, double height) {
    QPainterPath path;
    path.addRect(x, y, width, height);
    return path;
  }
  static QPainterPath Ellipse(double x, double y, double radius_x, double radius_y) {
    QPainterPath path;
    path.addEllipse(QPointF(x, y), radius_x, radius_y);
    return path;
  }
  // Counterclockwise from the right, in degrees.
  static QPainterPath Arc(double x, double y, double radius_x, double radius_y, double start,
                          double sweep) {
    const QRectF around(x - radius_x, y - radius_y, 2 * radius_x, 2 * radius_y);
    QPainterPath path;
    path.arcMoveTo(around, start);
    path.arcTo(around, start, sweep);
    return path;
  }

 private:
  QPen Pen(Qt::PenStyle style) const {
    constexpr double kWidth = 1.5;
    QPen pen(color_, kWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    if (style == Qt::CustomDashLine) {
      pen.setCapStyle(Qt::FlatCap);
      pen.setDashPattern({1.6, 1.4});
    }
    return pen;
  }
  QBrush BrushFor(Fill fill) const {
    if (fill == Fill::kNone) {
      return Qt::NoBrush;
    }
    QColor color = accent_;
    if (fill == Fill::kLight) {
      constexpr float kLight = 0.4F;
      color.setAlphaF(kLight);
    }
    return color;
  }

  QPainter& painter_;
  QColor color_;
  QColor accent_;
};

using Fill = Sketch::Fill;

// A box seen from above one of its edges.
constexpr std::array<QPointF, 7> kBox = {QPointF(12, 2.5), QPointF(20, 6.5), QPointF(20, 16.5),
                                         QPointF(12, 21),  QPointF(4, 16.5), QPointF(4, 6.5),
                                         QPointF(12, 11)};
void BoxFaces(Sketch& s, Fill top, Fill left, Fill right) {
  s.Area(Sketch::Closed({kBox[0], kBox[1], kBox[6], kBox[5]}), top);
  s.Area(Sketch::Closed({kBox[5], kBox[6], kBox[3], kBox[4]}), left);
  s.Area(Sketch::Closed({kBox[1], kBox[2], kBox[3], kBox[6]}), right);
}
void BoxLines(Sketch& s) {
  s.Polygon({kBox[0], kBox[1], kBox[2], kBox[3], kBox[4], kBox[5]});
  s.Line({kBox[5], kBox[6], kBox[1]});
  s.Line({kBox[6], kBox[3]});
}
void Box(Sketch& s) {
  BoxFaces(s, Fill::kLight, Fill::kNone, Fill::kNone);
  BoxLines(s);
}

void Cylinder(Sketch& s) {
  s.Shape(Sketch::Ellipse(12, 6, 7.5, 3), Fill::kLight);
  s.Line({{4.5, 6}, {4.5, 18}});
  s.Line({{19.5, 6}, {19.5, 18}});
  s.Shape(Sketch::Arc(12, 18, 7.5, 3, 180, 180));
}

void Tube(Sketch& s) {
  QPainterPath ring = Sketch::Ellipse(12, 6, 8, 3.6);
  ring.addPath(Sketch::Ellipse(12, 6, 4, 1.5));
  s.Shape(ring, Fill::kLight);
  s.Line({{4, 6}, {4, 17.5}});
  s.Line({{20, 6}, {20, 17.5}});
  s.Shape(Sketch::Arc(12, 17.5, 8, 3.6, 180, 180));
}

void Cone(Sketch& s) {
  QPainterPath path(QPointF(12, 2.5));
  path.lineTo(4, 17.5);
  path.arcTo(QRectF(4, 14.5, 16, 6), 180, 180);
  path.closeSubpath();
  s.Shape(path, Fill::kLight);
}

void Pyramid(Sketch& s) {
  s.Polygon({{12, 2.5}, {3, 16}, {10, 21}}, Fill::kLight);
  s.Polygon({{12, 2.5}, {10, 21}, {21, 16}});
}

void Sphere(Sketch& s) {
  s.Shape(Sketch::Ellipse(12, 12, 9, 9), Fill::kLight);
  s.Shape(Sketch::Arc(12, 12, 9, 3.2, 180, 180));
}

void Wedge(Sketch& s) {
  s.Polygon({{2.5, 15.5}, {11.5, 21}, {21, 8}, {12.5, 3}}, Fill::kLight);
  s.Line({{11.5, 21}, {21, 16}, {21, 8}});
}

void HexagonalPrism(Sketch& s) {
  s.Polygon({{3.5, 6.5}, {8, 3.5}, {16, 3.5}, {20.5, 6.5}, {16, 9.5}, {8, 9.5}}, Fill::kLight);
  s.Line({{3.5, 6.5}, {3.5, 17.5}, {8, 20.5}, {16, 20.5}, {20.5, 17.5}, {20.5, 6.5}});
  s.Line({{8, 9.5}, {8, 20.5}});
  s.Line({{16, 9.5}, {16, 20.5}});
}

void Tetrahedron(Sketch& s) {
  s.Polygon({{12, 3}, {21.5, 19.5}, {12, 14.5}}, Fill::kLight);
  s.Polygon({{12, 3}, {21.5, 19.5}, {2.5, 19.5}});
  s.Line({{2.5, 19.5}, {12, 14.5}});
}

void Torus(Sketch& s) {
  QPainterPath ring = Sketch::Ellipse(12, 12, 10, 6.5);
  ring.addPath(Sketch::Ellipse(12, 11, 4, 1.8));
  s.Shape(ring, Fill::kLight);
}

void AsHole(Sketch& s) {
  QPainterPath plate = Sketch::Rectangle(3, 3, 18, 18);
  plate.addPath(Sketch::Ellipse(12, 12, 5, 5));
  s.Area(plate, Fill::kLight);
  s.Shape(Sketch::Rectangle(3, 3, 18, 18));
  s.Dashed(Sketch::Ellipse(12, 12, 5, 5));
}

void CutHoles(Sketch& s) {
  QPainterPath plate = Sketch::Rectangle(3, 3, 18, 18);
  plate.addPath(Sketch::Ellipse(12, 12, 5, 5));
  s.Shape(plate, Fill::kLight);
}

void Text(Sketch& s) {
  s.Polygon(
      {{4, 4}, {20, 4}, {20, 8.5}, {14.3, 8.5}, {14.3, 20.5}, {9.7, 20.5}, {9.7, 8.5}, {4, 8.5}},
      Fill::kLight);
}

void TextOnFace(Sketch& s) {
  s.Shape(Sketch::Rectangle(2.5, 4, 19, 16), Fill::kLight);
  s.Line({{8, 8.5}, {16, 8.5}});
  s.Line({{12, 8.5}, {12, 16.5}});
}

void DrawnOutline(Sketch& s) {
  // Lines between corners, and an arc back to the start.
  s.Polygon({{5, 19}, {5, 7}, {12, 7}, {16, 8.6}, {18.6, 11.4}, {19.5, 15}, {19.5, 19}},
            Fill::kLight);
  for (const QPointF& corner : {QPointF(5, 19), QPointF(5, 7), QPointF(12, 7), QPointF(19.5, 19)}) {
    s.Shape(Sketch::Rectangle(corner.x() - 1.8, corner.y() - 1.8, 3.6, 3.6), Fill::kFull);
  }
}

void ScrewHole(Sketch& s) {
  // A plate that is cut through, with the screw above its hole.
  s.Polygon({{2, 12}, {5.5, 12}, {9.5, 15.5}, {9.5, 21.5}, {2, 21.5}}, Fill::kLight);
  s.Polygon({{22, 12}, {18.5, 12}, {14.5, 15.5}, {14.5, 21.5}, {22, 21.5}}, Fill::kLight);
  s.Polygon({{6.5, 2.5}, {17.5, 2.5}, {13.8, 6}, {13.8, 12}, {12, 14}, {10.2, 12}, {10.2, 6}});
}

void Page(Sketch& s) {
  s.Line({{11, 21}, {4, 21}, {4, 3}, {13, 3}, {18, 8}, {18, 11}});
  s.Line({{13, 3}, {13, 8}, {18, 8}});
}
void AddFiles(Sketch& s) {
  Page(s);
  s.Line({{17, 14}, {17, 22}});
  s.Line({{13, 18}, {21, 18}});
}

void Open(Sketch& s) {
  s.Line({{3, 19.5}, {3, 4.5}, {9, 4.5}, {11, 7}, {19, 7}, {19, 10}});
  s.Polygon({{3, 19.5}, {6.5, 10}, {22, 10}, {18.5, 19.5}}, Fill::kLight);
}

void Save(Sketch& s) {
  s.Polygon({{3.5, 3.5}, {17, 3.5}, {20.5, 7}, {20.5, 20.5}, {3.5, 20.5}});
  s.Shape(Sketch::Rectangle(7.5, 3.5, 8, 5.5));
  s.Shape(Sketch::Rectangle(7, 13, 10, 7.5), Fill::kLight);
}

// A model that is printed in layers, and goes somewhere else.
void OpenInSlicer(Sketch& s) {
  s.Shape(Sketch::Rectangle(3, 16.5, 12, 4), Fill::kLight);
  s.Shape(Sketch::Rectangle(3, 12.5, 12, 4));
  s.Shape(Sketch::Rectangle(3, 8.5, 12, 4), Fill::kLight);
  s.Arrow({14, 7}, {21, 3.5});
}

void Undo(Sketch& s) {
  QPainterPath path(QPointF(6, 8.5));
  path.lineTo(14, 8.5);
  path.arcTo(QRectF(9, 8.5, 10.5, 10.5), 90, -180);
  path.lineTo(8, 19);
  s.Shape(path);
  s.ArrowHead({2.5, 8.5}, {-1, 0});
  s.ArrowHead({3.5, 8.5}, {-1, 0});
}
void Redo(Sketch& s) {
  QPainterPath path(QPointF(18, 8.5));
  path.lineTo(10, 8.5);
  path.arcTo(QRectF(4.5, 8.5, 10.5, 10.5), 90, 180);
  path.lineTo(16, 19);
  s.Shape(path);
  s.ArrowHead({21.5, 8.5}, {1, 0});
  s.ArrowHead({20.5, 8.5}, {1, 0});
}

void Move(Sketch& s) {
  for (const QPointF& way : {QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)}) {
    s.Arrow(QPointF(12, 12) + way * 3, QPointF(12, 12) + way * 10);
  }
  s.Shape(Sketch::Rectangle(9.5, 9.5, 5, 5), Fill::kFull);
}

void Rotate(Sketch& s) {
  s.Shape(Sketch::Rectangle(8.5, 8.5, 7, 7), Fill::kLight);
  s.Shape(Sketch::Arc(12, 12, 9, 9, 60, -290));
  s.ArrowHead({18.2, 5.9}, {-0.9, -0.55});
}

void Scale(Sketch& s) {
  s.Dashed(Sketch::Rectangle(3, 3, 18, 18));
  s.Shape(Sketch::Rectangle(3, 13, 8, 8), Fill::kLight);
  s.Arrow({11.5, 12.5}, {18, 6});
}

void Duplicate(Sketch& s) {
  s.Line({{8, 8}, {8, 3}, {21, 3}, {21, 16}, {16, 16}});
  s.Shape(Sketch::Rectangle(3, 8, 13, 13), Fill::kLight);
}

void MakeCopies(Sketch& s) {
  s.Shape(Sketch::Rectangle(3, 3, 7, 7));
  s.Shape(Sketch::Rectangle(14, 3, 7, 7), Fill::kLight);
  s.Shape(Sketch::Rectangle(3, 14, 7, 7), Fill::kLight);
  s.Shape(Sketch::Rectangle(14, 14, 7, 7), Fill::kLight);
}

void Mirror(Sketch& s) {
  s.Dashed(Sketch::Open({{12, 2}, {12, 22}}));
  s.Polygon({{9, 5}, {9, 19}, {2, 19}});
  s.Polygon({{15, 5}, {15, 19}, {22, 19}}, Fill::kLight);
}

void PlaceAgainst(Sketch& s) {
  // What is turned goes flat to the side of the other.
  s.Shape(Sketch::Rectangle(14.5, 3, 7, 18));
  s.Polygon({{2, 14.5}, {7, 9.5}, {12, 14.5}, {7, 19.5}}, Fill::kLight);
  s.Shape(Sketch::Arc(7, 9, 5, 5, 170, -125));
  s.ArrowHead({12.4, 7.6}, {0.75, 1});
}

void Push(Sketch& s) {
  s.Shape(Sketch::Rectangle(2, 8, 8, 8), Fill::kLight);
  s.Arrow({11.5, 12}, {18.5, 12});
  s.Line({{20.5, 3}, {20.5, 21}});
}

// A piece of a jigsaw puzzle.
void PluginTools(Sketch& s) {
  QPainterPath path(QPointF(3, 8));
  path.lineTo(8, 8);
  path.arcTo(QRectF(7.5, 2.5, 6, 6), 215, -250);
  path.lineTo(18, 8);
  path.lineTo(18, 12);
  path.arcTo(QRectF(16.5, 11.5, 5.5, 5.5), 125, -250);
  path.lineTo(18, 21.5);
  path.lineTo(3, 21.5);
  path.closeSubpath();
  s.Shape(path, Fill::kLight);
}

void Align(Sketch& s) {
  s.Line({{3.5, 2.5}, {3.5, 21.5}});
  s.Shape(Sketch::Rectangle(3.5, 5, 9, 5.5), Fill::kLight);
  s.Shape(Sketch::Rectangle(3.5, 13.5, 16, 5.5), Fill::kLight);
}

void Settle(Sketch& s) {
  s.Line({{2.5, 21}, {21.5, 21}});
  s.Shape(Sketch::Rectangle(7, 2.5, 10, 8), Fill::kLight);
  s.Arrow({12, 12}, {12, 19.5});
}

void LayFace(Sketch& s) {
  s.Line({{2.5, 21}, {21.5, 21}});
  s.Polygon({{5, 11.5}, {11, 5}, {17, 11}, {10.5, 17.5}});
  s.Area(Sketch::Closed({{4, 11}, {5.8, 9.4}, {12.3, 16}, {10.5, 17.8}}), Fill::kFull);
  s.Shape(Sketch::Arc(12, 12, 9, 9, 40, -55));
  s.ArrowHead({19.8, 16.6}, {-0.5, 1});
}

void Arrange(Sketch& s) {
  s.Shape(Sketch::Rectangle(2.5, 2.5, 19, 19));
  s.Shape(Sketch::Rectangle(5.5, 5.5, 5, 5), Fill::kLight);
  s.Shape(Sketch::Rectangle(13.5, 5.5, 5, 5), Fill::kLight);
  s.Shape(Sketch::Rectangle(5.5, 13.5, 5, 5), Fill::kLight);
}

void Group(Sketch& s) {
  s.Dashed(Sketch::Rectangle(2, 2, 20, 20));
  s.Shape(Sketch::Rectangle(5, 5, 7, 7), Fill::kLight);
  s.Shape(Sketch::Rectangle(12, 12, 7, 7), Fill::kLight);
}
void Ungroup(Sketch& s) {
  s.Shape(Sketch::Rectangle(2, 2, 7.5, 7.5), Fill::kLight);
  s.Shape(Sketch::Rectangle(14.5, 14.5, 7.5, 7.5), Fill::kLight);
  s.Arrow({16, 8}, {21.5, 2.5});
  s.Arrow({8, 16}, {2.5, 21.5});
}
void Separate(Sketch& s) {
  s.Polygon({{2, 4}, {10, 4}, {7.5, 9}, {10.5, 14}, {8, 20}, {2, 20}}, Fill::kLight);
  s.Polygon({{22, 4}, {14.5, 4}, {12, 9}, {15, 14}, {12.5, 20}, {22, 20}}, Fill::kLight);
}

void Magnet(Sketch& s) {
  QPainterPath path(QPointF(4, 3));
  path.lineTo(4, 12);
  path.arcTo(QRectF(4, 4, 16, 16), 180, 180);
  path.lineTo(20, 3);
  path.lineTo(15, 3);
  path.lineTo(15, 12);
  path.arcTo(QRectF(9, 9, 6, 6), 0, -180);
  path.lineTo(9, 3);
  path.closeSubpath();
  s.Shape(path);
  s.Shape(Sketch::Rectangle(4, 3, 5, 4.5), Fill::kFull);
  s.Shape(Sketch::Rectangle(15, 3, 5, 4.5), Fill::kFull);
}

void SnapToGrid(Sketch& s) {
  for (const double at : {5.0, 12.0, 19.0}) {
    s.Line({{at, 2.5}, {at, 21.5}});
    s.Line({{2.5, at}, {21.5, at}});
  }
  s.Shape(Sketch::Ellipse(12, 12, 3.5, 3.5), Fill::kFull);
}

// Two shapes that overlap.
QPainterPath First() { return Sketch::Rectangle(2.5, 2.5, 12.5, 12.5); }
QPainterPath Second() { return Sketch::Ellipse(14.5, 14.5, 7, 7); }

void Merge(Sketch& s) { s.Shape(First().united(Second()), Fill::kLight); }
void Join(Sketch& s) {
  // Two blocks with a passage through both, and nothing between them.
  s.Area(Sketch::Rectangle(2, 3, 20, 5), Fill::kLight);
  s.Area(Sketch::Rectangle(2, 16, 20, 5), Fill::kLight);
  s.Polygon({{2, 3}, {22, 3}, {22, 8}, {2, 8}});
  s.Polygon({{2, 16}, {22, 16}, {22, 21}, {2, 21}});
  s.Dashed(Sketch::Open({{12, 3}, {12, 8}}));
  s.Dashed(Sketch::Open({{12, 16}, {12, 21}}));
  s.Arrow({3, 12}, {10.5, 12});
  s.Arrow({21, 12}, {13.5, 12});
}
void Subtract(Sketch& s) {
  s.Dashed(Second());
  s.Shape(First().subtracted(Second()), Fill::kLight);
}
void SubtractFromAll(Sketch& s) {
  // One bolt through three plates.
  const QPainterPath bolt = Sketch::Rectangle(8.5, 1.5, 7, 21);
  for (const double top : {4.0, 10.0, 16.0}) {
    s.Shape(Sketch::Rectangle(2, top, 20, 4).subtracted(bolt), Fill::kLight);
  }
  s.Dashed(bolt);
}
void Intersect(Sketch& s) {
  s.Dashed(First());
  s.Dashed(Second());
  s.Shape(First().intersected(Second()), Fill::kLight);
}
void Split(Sketch& s) {
  s.Polygon({{3, 3}, {18, 3}, {3, 16}}, Fill::kLight);
  s.Polygon({{21, 21}, {21, 7}, {6, 21}});
  s.Dashed(Sketch::Open({{1.5, 20.5}, {22.5, 2}}));
}

void MoveFace(Sketch& s) {
  // A box whose top goes up.
  s.Shape(Sketch::Rectangle(3, 14, 18, 7.5), Fill::kLight);
  s.Dashed(Sketch::Open({{3, 14}, {3, 9}, {21, 9}, {21, 14}}));
  s.Arrow({12, 14}, {12, 1.8});
}

void RoundEdges(Sketch& s) {
  // A corner that was sharp.
  QPainterPath shape;
  shape.moveTo(3, 21);
  shape.lineTo(3, 15);
  shape.cubicTo(3, 8.4, 8.4, 3, 15, 3);
  shape.lineTo(21, 3);
  shape.lineTo(21, 21);
  shape.closeSubpath();
  s.Shape(shape, Fill::kLight);
  s.Dashed(Sketch::Open({{3, 12}, {3, 3}, {12, 3}}));
}

void Thread(Sketch& s) {
  // A screw whose turns go up to the right.
  s.Polygon({{7, 2.5}, {17, 2.5}, {17, 19.5}, {15, 21.5}, {9, 21.5}, {7, 19.5}}, Fill::kLight);
  for (const double y : {7.5, 12.0, 16.5}) {
    s.Line({{5, y + 1.5}, {19, y - 1.5}});
  }
}

void Hollow(Sketch& s) {
  // A box that is cut open, with a hole at the bottom.
  QPainterPath walls = Sketch::Rectangle(3, 3, 18, 18);
  walls = walls.subtracted(Sketch::Rectangle(7, 7, 10, 10));
  walls = walls.subtracted(Sketch::Rectangle(10, 16, 4, 6));
  s.Shape(walls, Fill::kLight);
}

void Simplify(Sketch& s) {
  // Many triangles on the left, and few on the right.
  s.Shape(Sketch::Closed({{2, 20}, {12, 3}, {22, 20}}), Fill::kLight);
  s.Line({{12, 3}, {12, 20}});
  s.Line({{7, 11.5}, {12, 11.5}});
  s.Line({{7, 11.5}, {7, 20}});
  s.Line({{7, 11.5}, {12, 20}});
  s.Line({{4.5, 15.75}, {7, 20}});
}

void Smooth(Sketch& s) {
  // A jagged line above, and a wave below.
  s.Line({{2, 9}, {5, 3}, {8, 9}, {11, 4}, {14, 9.5}, {17, 3}, {20, 8}, {22, 5}});
  QPainterPath wave(QPointF(2, 16.5));
  wave.cubicTo(6, 11.5, 9, 11.5, 12, 15);
  wave.cubicTo(15, 18.5, 18, 18.5, 22, 13.5);
  wave.lineTo(22, 21.5);
  wave.lineTo(2, 21.5);
  wave.closeSubpath();
  s.Shape(wave, Fill::kLight);
}

void Offset(Sketch& s) {
  // A shape inside a larger one of the same form.
  s.Shape(Sketch::Rectangle(7.5, 7.5, 9, 9), Fill::kFull);
  s.Dashed(Sketch::Rectangle(2.5, 2.5, 19, 19));
  s.Line({{12, 7.5}, {12, 3.5}});
  s.Line({{12, 16.5}, {12, 20.5}});
  s.Line({{7.5, 12}, {3.5, 12}});
  s.Line({{16.5, 12}, {20.5, 12}});
}

void ExtrudeDown(Sketch& s) {
  // A dome on straight sides, and an arrow down in it.
  QPainterPath path(QPointF(4, 21));
  path.lineTo(4, 11);
  path.cubicTo(4, 0.5, 20, 0.5, 20, 11);
  path.lineTo(20, 21);
  path.closeSubpath();
  s.Shape(path, Fill::kLight);
  s.Line({{4, 11}, {20, 11}});
  s.Line({{12, 13}, {12, 19}});
  s.Line({{9, 16.5}, {12, 19}, {15, 16.5}});
}

void SelectFaces(Sketch& s) {
  // A box with one side marked, and a pointer on it.
  s.Polygon({{12, 2}, {21, 6.5}, {12, 11}, {3, 6.5}});
  s.Polygon({{12, 11}, {21, 6.5}, {21, 16.5}, {12, 21}});
  QPainterPath side(QPointF(3, 6.5));
  side.lineTo(12, 11);
  side.lineTo(12, 21);
  side.lineTo(3, 16.5);
  side.closeSubpath();
  s.Shape(side, Sketch::Fill::kFull);
}

void PaintColor(Sketch& s) {
  // A brush, and what it has painted.
  s.Polygon({{12.5, 11}, {19.5, 3}, {21.5, 5}, {14, 12.5}});
  QPainterPath tip(QPointF(12.5, 11));
  tip.lineTo(14, 12.5);
  tip.cubicTo(14.5, 17, 10, 18, 7, 16.5);
  tip.cubicTo(9.5, 15.5, 8.5, 11.5, 12.5, 11);
  s.Shape(tip, Sketch::Fill::kFull);
  s.Line({{3, 21}, {21, 21}});
}

void PaintBrush(Sketch& s) {
  // A line that is still wet, and the round brush at its end.
  QPainterPath line(QPointF(3, 19));
  line.cubicTo(5, 11, 9, 20, 13, 13);
  line.lineTo(16, 16);
  line.cubicTo(11, 24, 8, 16, 7, 21);
  line.closeSubpath();
  s.Shape(line, Sketch::Fill::kFull);
  s.Polygon(
      {{16, 4}, {19.5, 5.5}, {21, 9}, {19.5, 12.5}, {16, 14}, {12.5, 12.5}, {11, 9}, {12.5, 5.5}},
      Sketch::Fill::kLight);
}

void Repair(Sketch& s) {
  // A wrench.
  QPainterPath path(QPointF(14.6, 3.4));
  path.arcTo(QRectF(11, 3, 10, 10), 120, 0.1);
  path.lineTo(14.8, 7.2);
  path.lineTo(17, 9.4);
  path.lineTo(20.7, 7.6);
  path.arcTo(QRectF(11, 3, 10, 10), 5, -120);
  path.lineTo(6.6, 20.4);
  path.arcTo(QRectF(3, 16, 5, 5), 315, -180);
  path.lineTo(11.4, 9.7);
  path.arcTo(QRectF(11, 3, 10, 10), 200, -80);
  path.closeSubpath();
  s.Shape(path, Fill::kLight);
}

// Two triangles, which the pictures for editing a mesh have in common.
constexpr QPointF kMeshLeft(4, 12);
constexpr QPointF kMeshTop(12, 4);
constexpr QPointF kMeshRight(20, 12);
constexpr QPointF kMeshLow(12, 20);
void MeshLines(Sketch& s) {
  s.Polygon({kMeshLeft, kMeshTop, kMeshRight, kMeshLow});
  s.Line({kMeshTop, kMeshLow});
}
void MeshVertices(Sketch& s) {
  MeshLines(s);
  for (const QPointF& corner : {kMeshLeft, kMeshTop, kMeshRight, kMeshLow}) {
    s.Dot(corner, 2.8);
  }
}
void MeshEdges(Sketch& s) {
  MeshLines(s);
  s.Polygon({{10.6, 4}, {13.4, 4}, {13.4, 20}, {10.6, 20}}, Fill::kFull);
}
void MeshTriangles(Sketch& s) {
  s.Polygon({kMeshLeft, kMeshTop, kMeshLow}, Fill::kFull);
  s.Polygon({kMeshRight, kMeshTop, kMeshLow});
}
void MeshShells(Sketch& s) {
  // One of two pieces.
  s.Polygon({{9, 2.5}, {16, 9.5}, {9, 16.5}, {2, 9.5}}, Fill::kFull);
  s.Polygon({{18, 13}, {22, 17}, {18, 21}, {14, 17}});
}
void EditMesh(Sketch& s) {
  s.Polygon({kMeshLeft, kMeshTop, kMeshRight, kMeshLow}, Fill::kLight);
  s.Line({kMeshTop, kMeshLow});
  s.Dot(kMeshTop, 2.8);
  s.Dot(kMeshLow, 2.8);
}
void MeshGrow(Sketch& s) {
  s.Polygon({{12, 8}, {16, 12}, {12, 16}, {8, 12}}, Fill::kFull);
  s.Arrow({12, 7}, {12, 1.5});
  s.Arrow({12, 17}, {12, 22.5});
  s.Arrow({7, 12}, {1.5, 12});
  s.Arrow({17, 12}, {22.5, 12});
}
void MeshBrush(Sketch& s) {
  s.Polygon({{2, 21}, {5, 15}, {9, 14}, {10, 18}, {7, 21}}, Fill::kFull);
  s.Line({{10, 14.5}, {20, 3}});
  s.Line({{11.5, 16}, {21.5, 4.5}});
}
void MeshBrushBigger(Sketch& s) {
  s.Polygon({{12, 2}, {19, 5}, {22, 12}, {19, 19}, {12, 22}, {5, 19}, {2, 12}, {5, 5}},
            Fill::kLight);
  s.Line({{7, 12}, {17, 12}});
  s.Line({{12, 7}, {12, 17}});
}
void MeshBrushSmaller(Sketch& s) {
  s.Polygon({{12, 5}, {17, 7}, {19, 12}, {17, 17}, {12, 19}, {7, 17}, {5, 12}, {7, 7}},
            Fill::kLight);
  s.Line({{9, 12}, {15, 12}});
}
void MeshLasso(Sketch& s) {
  s.Polygon({{12, 3}, {18, 4}, {22, 9}, {19, 14}, {12, 16}, {5, 14}, {2, 9}, {6, 4}}, Fill::kLight);
  s.Line({{7, 15}, {9, 18}, {6, 22}});
}
void MeshShrink(Sketch& s) {
  s.Polygon({{12, 9}, {15, 12}, {12, 15}, {9, 12}}, Fill::kFull);
  s.Arrow({12, 1.5}, {12, 8});
  s.Arrow({12, 22.5}, {12, 16});
  s.Arrow({1.5, 12}, {8, 12});
  s.Arrow({22.5, 12}, {16, 12});
}
void MeshConnected(Sketch& s) {
  s.Polygon({kMeshLeft, kMeshTop, kMeshRight, kMeshLow}, Fill::kFull);
  s.Line({kMeshTop, kMeshLow});
  s.Line({kMeshLeft, kMeshRight});
}
void MeshExtract(Sketch& s) {
  s.Polygon({{3, 10}, {9, 10}, {9, 21}, {3, 21}}, Fill::kLight);
  s.Polygon({{14, 12}, {21, 12}, {21, 21}, {14, 21}}, Fill::kFull);
  s.Arrow({6, 5}, {18, 5});
}
void MeshExtrude(Sketch& s) {
  // A step on a surface, and which way it went.
  s.Line({{2, 20}, {6, 20}});
  s.Line({{18, 20}, {22, 20}});
  s.Polygon({{6, 13}, {18, 13}, {18, 20}, {6, 20}}, Fill::kFull);
  s.Arrow({12, 10}, {12, 2.5});
}
void MeshLineUp(Sketch& s) {
  s.Line({{2, 12}, {22, 12}});
  s.Polygon({{10, 10}, {14, 10}, {14, 14}, {10, 14}}, Fill::kFull);
  s.Arrow({5, 3}, {5, 9.5});
  s.Arrow({19, 21}, {19, 14.5});
}
void MeshMerge(Sketch& s) {
  s.Polygon({{10, 10}, {14, 10}, {14, 14}, {10, 14}}, Fill::kFull);
  s.Arrow({3, 3}, {8.5, 8.5});
  s.Arrow({21, 3}, {15.5, 8.5});
  s.Arrow({12, 22}, {12, 16});
}
void MeshAddFaces(Sketch& s) {
  s.Line({{3, 4}, {3, 20}});
  s.Line({{21, 4}, {21, 20}});
  s.Polygon({{7, 5}, {17, 5}, {7, 19}}, Fill::kFull);
  s.Polygon({{17, 5}, {17, 19}, {7, 19}}, Fill::kLight);
}
void MeshDivide(Sketch& s) {
  s.Polygon({{12, 3}, {22, 20}, {2, 20}});
  s.Polygon({{7, 11.5}, {17, 11.5}, {12, 20}}, Fill::kFull);
}
void MeshRemesh(Sketch& s) {
  // Three alike beside each other.
  s.Polygon({{2, 20}, {8.7, 5}, {15.3, 20}}, Fill::kLight);
  s.Polygon({{8.7, 5}, {22, 5}, {15.3, 20}}, Fill::kFull);
}
void MeshRebuild(Sketch& s) {
  // A new skin over a crumpled surface.
  s.Line({{3, 20}, {6, 14.5}, {9, 18}, {12, 12.5}, {15, 18}, {18, 14.5}, {21, 20}});
  QPainterPath skin(QPointF(2, 16));
  skin.cubicTo(5, 2, 19, 2, 22, 16);
  skin.lineTo(19, 11.5);
  skin.cubicTo(16, 7, 8, 7, 5, 11.5);
  skin.closeSubpath();
  s.Shape(skin, Fill::kFull);
}
void MeshThicken(Sketch& s) {
  // A bowed surface with a new side behind it.
  QPainterPath wall(QPointF(2, 9));
  wall.cubicTo(8, 2, 16, 2, 22, 9);
  wall.lineTo(18.5, 13);
  wall.cubicTo(14, 8, 10, 8, 5.5, 13);
  wall.closeSubpath();
  s.Shape(wall, Fill::kFull);
  s.Line({{12, 12.5}, {12, 21}});
  s.Line({{9, 18}, {12, 21}, {15, 18}});
}
void InvertSelection(Sketch& s) {
  // What was empty is full.
  s.Polygon({{3, 3}, {21, 3}, {21, 21}, {3, 21}}, Fill::kFull);
  s.Polygon({{8, 8}, {16, 8}, {16, 16}, {8, 16}});
}
void Delete(Sketch& s) {
  s.Line({{3.5, 6}, {20.5, 6}});
  s.Line({{9, 6}, {9, 3}, {15, 3}, {15, 6}});
  s.Polygon({{5.5, 6}, {18.5, 6}, {17.3, 21}, {6.7, 21}}, Fill::kLight);
  s.Line({{10, 10}, {10.3, 17}});
  s.Line({{14, 10}, {13.7, 17}});
}

void Corners(Sketch& s) {
  s.Line({{2.5, 7}, {2.5, 2.5}, {7, 2.5}});
  s.Line({{17, 2.5}, {21.5, 2.5}, {21.5, 7}});
  s.Line({{21.5, 17}, {21.5, 21.5}, {17, 21.5}});
  s.Line({{7, 21.5}, {2.5, 21.5}, {2.5, 17}});
}
void ZoomToFit(Sketch& s) {
  Corners(s);
  s.Polygon({{12, 5.5}, {17.5, 8.5}, {17.5, 15}, {12, 18.5}, {6.5, 15}, {6.5, 8.5}}, Fill::kLight);
  s.Line({{6.5, 8.5}, {12, 11.5}, {17.5, 8.5}});
  s.Line({{12, 11.5}, {12, 18.5}});
}
void ZoomToSelection(Sketch& s) {
  Corners(s);
  s.Dashed(Sketch::Rectangle(5.5, 5.5, 5, 5));
  s.Shape(Sketch::Rectangle(10.5, 10.5, 8, 8), Fill::kFull);
}

// With another brightness on each side.
void ShadeBox(Sketch& s) {
  BoxFaces(s, Fill::kLight, Fill::kLight, Fill::kFull);
  BoxFaces(s, Fill::kNone, Fill::kLight, Fill::kNone);
}
void Shaded(Sketch& s) {
  ShadeBox(s);
  s.Polygon({kBox[0], kBox[1], kBox[2], kBox[3], kBox[4], kBox[5]});
}
void Edges(Sketch& s) {
  ShadeBox(s);
  BoxLines(s);
  s.Line({kBox[5], kBox[3]});
  s.Line({kBox[3], kBox[1]});
  s.Line({kBox[5], kBox[1]});
}
void Wireframe(Sketch& s) {
  BoxLines(s);
  s.Line({kBox[5], kBox[3]});
  s.Line({kBox[3], kBox[1]});
  s.Line({kBox[5], kBox[1]});
}
void SmoothShading(Sketch& s) {
  // A ball that is flat on one side and round on the other.
  s.Area(Sketch::Closed({{12, 3}, {5, 6.5}, {3, 13}, {7, 19.5}, {12, 21}}), Fill::kLight);
  s.Line({{12, 3}, {5, 6.5}, {3, 13}, {7, 19.5}, {12, 21}});
  s.Line({{12, 3}, {12, 21}});
  s.Line({{5, 6.5}, {12, 9}});
  s.Line({{3, 13}, {12, 15}});
  s.Shape(Sketch::Arc(12, 12, 9, 9, 90, -180));
}
void XRay(Sketch& s) {
  BoxFaces(s, Fill::kLight, Fill::kLight, Fill::kLight);
  s.Polygon({kBox[0], kBox[1], kBox[2], kBox[3], kBox[4], kBox[5]});
  s.Shape(Sketch::Ellipse(12, 12, 4, 4), Fill::kFull);
}

void Perspective(Sketch& s) {
  s.Shape(Sketch::Rectangle(2.5, 8.5, 13, 13), Fill::kLight);
  s.Shape(Sketch::Rectangle(14.5, 3, 6, 6));
  s.Line({{2.5, 8.5}, {14.5, 3}});
  s.Line({{15.5, 21.5}, {20.5, 9}});
}
void Orthographic(Sketch& s) {
  s.Shape(Sketch::Rectangle(2.5, 8.5, 13, 13), Fill::kLight);
  s.Line({{2.5, 8.5}, {8.5, 2.5}, {21.5, 2.5}, {21.5, 15.5}, {15.5, 21.5}});
  s.Line({{15.5, 8.5}, {21.5, 2.5}});
}

void Section(Sketch& s) {
  s.Dashed(Sketch::Open({{12, 2.5}, {21, 2.5}, {21, 21.5}, {12, 21.5}}));
  s.Shape(Sketch::Rectangle(3, 2.5, 9, 19), Fill::kLight);
  s.Line({{3, 9}, {9.5, 2.5}});
  s.Line({{3, 15.5}, {12, 6.5}});
  s.Line({{3.5, 21.5}, {12, 13}});
}

void Measure(Sketch& s) {
  s.Shape(Sketch::Rectangle(2, 12, 20, 8.5), Fill::kLight);
  for (const double at : {6.0, 10.0, 14.0, 18.0}) {
    s.Line({{at, 12}, {at, at == 10 || at == 18 ? 16.5 : 14.8}});
  }
  s.Arrow({12, 6}, {21.5, 6});
  s.Arrow({12, 6}, {2.5, 6});
}

void Dimensions(Sketch& s) {
  // As in a drawing: a box, and how wide it is.
  s.Shape(Sketch::Rectangle(4, 12, 16, 9), Fill::kLight);
  s.Line({{4, 3}, {4, 10}});
  s.Line({{20, 3}, {20, 10}});
  s.Arrow({12, 6}, {19.5, 6});
  s.Arrow({12, 6}, {4.5, 6});
}

void WorkPlane(Sketch& s) {
  s.Polygon({{2, 16}, {9, 9}, {22, 9}, {15, 16}}, Fill::kLight);
  s.Line({{8.5, 16}, {15.5, 9}});
  s.Line({{5.5, 12.5}, {18.5, 12.5}});
  s.Arrow({12, 12.5}, {12, 2.5});
}

void CheckFit(Sketch& s) {
  s.Shape(Sketch::Rectangle(2.5, 2.5, 12, 12), Fill::kLight);
  s.Shape(Sketch::Rectangle(9.5, 9.5, 12, 12), Fill::kLight);
  s.Shape(Sketch::Rectangle(9.5, 9.5, 5, 5));
}

void CenterOfMass(Sketch& s) {
  s.Polygon({{7, 3}, {21, 3}, {15, 17}, {8, 17}}, Fill::kLight);
  s.Shape(Sketch::Rectangle(11, 7, 3, 3));
  s.Dashed(Sketch::Open({{12.5, 10}, {12.5, 21}}));
  s.Line({{3, 21}, {21, 21}});
}

void Overhangs(Sketch& s) {
  s.Shape(Sketch::Closed({{3, 3}, {21, 3}, {21, 7}, {11, 15}, {11, 21}, {3, 21}}), Fill::kLight);
  s.Dashed(Sketch::Open({{15, 15}, {15, 21}}));
  s.Dashed(Sketch::Open({{20, 11}, {20, 21}}));
}

void ThinWalls(Sketch& s) {
  // A wall between two thick ends, and arrows at its sides.
  s.Polygon({{3, 3},
             {21, 3},
             {21, 7},
             {13.5, 7},
             {13.5, 17},
             {21, 17},
             {21, 21},
             {3, 21},
             {3, 17},
             {10.5, 17},
             {10.5, 7},
             {3, 7}},
            Fill::kLight);
  s.Line({{2.5, 12}, {7.5, 12}});
  s.Line({{5.5, 10}, {7.5, 12}, {5.5, 14}});
  s.Line({{21.5, 12}, {16.5, 12}});
  s.Line({{18.5, 10}, {16.5, 12}, {18.5, 14}});
}

void Faults(Sketch& s) {
  s.Polygon({{12, 3}, {22, 20.5}, {2, 20.5}}, Fill::kLight);
  s.Line({{12, 9.5}, {12, 14.5}});
  s.Dot({12, 17.5}, 1.2);
}

void ViewCube(Sketch& s) {
  s.Polygon({{12, 2}, {18, 5}, {18, 12.5}, {12, 16}, {6, 12.5}, {6, 5}});
  s.Area(Sketch::Closed({{12, 2}, {18, 5}, {12, 8}, {6, 5}}), Fill::kFull);
  s.Line({{6, 5}, {12, 8}, {18, 5}});
  s.Line({{12, 8}, {12, 16}});
  s.Shape(Sketch::Arc(12, 14.5, 10, 6.5, 170, 170));
  s.ArrowHead({21.9, 11.6}, {0.25, -1});
}

void Isolate(Sketch& s) {
  QPainterPath eye(QPointF(2, 12));
  eye.quadTo(12, 1, 22, 12);
  eye.quadTo(12, 23, 2, 12);
  s.Shape(eye);
  s.Shape(Sketch::Ellipse(12, 12, 3.5, 3.5), Fill::kFull);
}

// Half of a disk is dark.
void DarkOrLight(Sketch& s) {
  s.Shape(Sketch::Ellipse(12, 12, 8.5, 8.5));
  QPainterPath half = Sketch::Arc(12, 12, 8.5, 8.5, 90, 180);
  half.closeSubpath();
  s.Shape(half, Fill::kFull);
}

// A window with a list at its right.
void ObjectList(Sketch& s) {
  s.Shape(Sketch::Rectangle(2.5, 4, 19, 16));
  s.Shape(Sketch::Rectangle(13, 4, 8.5, 16), Fill::kLight);
  for (const double y : {8.0, 12.0, 16.0}) {
    s.Line({{15.5, y}, {19, y}});
  }
}

struct Picture {
  std::string_view name;
  void (*draw)(Sketch&);
};
constexpr std::array kPictures = {
    Picture{action::kOpen, Open},
    Picture{action::kSave, Save},
    Picture{action::kOpenInSlicer, OpenInSlicer},
    Picture{action::kAddFiles, AddFiles},
    Picture{action::kUndo, Undo},
    Picture{action::kRedo, Redo},
    Picture{action::kInsertBox, Box},
    Picture{action::kInsertCylinder, Cylinder},
    Picture{action::kInsertCone, Cone},
    Picture{action::kInsertPyramid, Pyramid},
    Picture{action::kInsertSphere, Sphere},
    Picture{action::kInsertWedge, Wedge},
    Picture{action::kInsertPrism, HexagonalPrism},
    Picture{action::kInsertTetrahedron, Tetrahedron},
    Picture{action::kInsertTorus, Torus},
    Picture{action::kInsertTube, Tube},
    Picture{action::kInsertText, Text},
    Picture{action::kTextOnFace, TextOnFace},
    Picture{action::kOutline, DrawnOutline},
    Picture{action::kScrewHole, ScrewHole},
    Picture{action::kMoveTool, Move},
    Picture{action::kRotateTool, Rotate},
    Picture{action::kScaleTool, Scale},
    Picture{action::kDuplicate, Duplicate},
    Picture{action::kMakeCopies, MakeCopies},
    Picture{action::kPlaceAgainst, PlaceAgainst},
    Picture{action::kSettle, Settle},
    Picture{action::kLayFace, LayFace},
    Picture{action::kArrange, Arrange},
    Picture{action::kGroup, Group},
    Picture{action::kUngroup, Ungroup},
    Picture{action::kSeparate, Separate},
    Picture{action::kSnapToObjects, Magnet},
    Picture{action::kSnapToGrid, SnapToGrid},
    Picture{action::kMerge, Merge},
    Picture{action::kJoin, Join},
    Picture{action::kSubtract, Subtract},
    Picture{action::kSubtractFromAll, SubtractFromAll},
    Picture{action::kIntersect, Intersect},
    Picture{action::kSplit, Split},
    Picture{action::kMoveFace, MoveFace},
    Picture{action::kHollow, Hollow},
    Picture{action::kThicken, MeshThicken},
    Picture{action::kSimplify, Simplify},
    Picture{action::kSmooth, Smooth},
    Picture{action::kOffset, Offset},
    Picture{action::kRoundEdges, RoundEdges},
    Picture{action::kThread, Thread},
    Picture{action::kExtrudeDown, ExtrudeDown},
    Picture{action::kColor, PaintColor},
    Picture{action::kPaintBrush, PaintBrush},
    Picture{action::kSelectFaces, SelectFaces},
    Picture{action::kCutHoles, CutHoles},
    Picture{action::kRepair, Repair},
    Picture{action::kDelete, Delete},
    Picture{action::kEditMesh, EditMesh},
    Picture{action::kMeshVertices, MeshVertices},
    Picture{action::kMeshEdges, MeshEdges},
    Picture{action::kMeshTriangles, MeshTriangles},
    Picture{action::kMeshShells, MeshShells},
    Picture{action::kMeshGrow, MeshGrow},
    Picture{action::kMeshShrink, MeshShrink},
    Picture{action::kMeshBrush, MeshBrush},
    Picture{action::kMeshBrushBigger, MeshBrushBigger},
    Picture{action::kMeshBrushSmaller, MeshBrushSmaller},
    Picture{action::kMeshConnected, MeshConnected},
    Picture{action::kMeshLasso, MeshLasso},
    Picture{action::kMeshExtract, MeshExtract},
    Picture{action::kMeshExtrude, MeshExtrude},
    Picture{action::kMeshLineUp, MeshLineUp},
    Picture{action::kMeshMerge, MeshMerge},
    Picture{action::kMeshAddFaces, MeshAddFaces},
    Picture{action::kMeshDivide, MeshDivide},
    Picture{action::kMeshRemesh, MeshRemesh},
    Picture{action::kMeshWrap, MeshRebuild},
    Picture{action::kMeshThicken, MeshThicken},
    Picture{action::kMeshSimplify, Simplify},
    Picture{action::kMeshSmooth, Smooth},
    Picture{action::kInvertSelection, InvertSelection},
    Picture{action::kZoomToFit, ZoomToFit},
    Picture{action::kZoomToSelection, ZoomToSelection},
    Picture{action::kShaded, Shaded},
    Picture{action::kEdges, Edges},
    Picture{action::kWireframe, Wireframe},
    Picture{action::kXray, XRay},
    Picture{action::kSmoothShading, SmoothShading},
    Picture{action::kSection, Section},
    Picture{action::kMeasure, Measure},
    Picture{action::kDimensions, Dimensions},
    Picture{action::kWorkPlane, WorkPlane},
    Picture{action::kCheckFit, CheckFit},
    Picture{action::kBalance, CenterOfMass},
    Picture{action::kOverhangs, Overhangs},
    Picture{action::kThinWalls, ThinWalls},
    Picture{action::kShowFaults, Faults},
    Picture{action::kShowCube, ViewCube},
    Picture{action::kDarkForNow, DarkOrLight},
    Picture{action::kShowObjectList, ObjectList},
    Picture{action::kIsolate, Isolate},
    // Not actions, but menus or one side of a switch.
    Picture{"holes", AsHole},
    Picture{"mirror", Mirror},
    Picture{"push", Push},
    Picture{"plugin_tools", PluginTools},
    Picture{"mesh.repair", Repair},
    Picture{"align", Align},
    Picture{"perspective", Perspective},
    Picture{"orthographic", Orthographic},
};

}  // namespace

ToolIcon::ToolIcon(QQuickItem* parent) : QQuickPaintedItem(parent) { setAntialiasing(true); }

void ToolIcon::setName(const QString& name) {
  if (name != name_) {
    name_ = name;
    update();
    emit changed();
  }
}

void ToolIcon::setColor(const QColor& color) {
  if (color != color_) {
    color_ = color;
    update();
    emit changed();
  }
}

void ToolIcon::setAccent(const QColor& accent) {
  if (accent != accent_) {
    accent_ = accent;
    update();
    emit changed();
  }
}

QStringList ToolIcon::names() {
  QStringList result;
  for (const Picture& picture : kPictures) {
    result.append(
        QString::fromUtf8(picture.name.data(), static_cast<qsizetype>(picture.name.size())));
  }
  return result;
}

void ToolIcon::paint(QPainter* painter) {
  const std::string wanted = name_.toStdString();
  const auto picture = std::ranges::find(kPictures, wanted, &Picture::name);
  if (picture == kPictures.end()) {
    return;
  }
  constexpr double kSize = 24;
  const double scale = std::min(width(), height()) / kSize;
  painter->scale(scale, scale);
  Sketch sketch(*painter, color_, accent_);
  picture->draw(sketch);
}

}  // namespace mulciber
