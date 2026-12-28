#include "svg/stroke.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <numbers>
#include <utility>

namespace mulciber_svg {
namespace {

constexpr double kPi = std::numbers::pi;

double Cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }
double Dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
double Length(Point a) { return std::hypot(a.x, a.y); }

// Draws one side of a line and then the other, always to the right of where it goes. Where a line
// turns away from the side, it goes through the corner itself. So every place is as often inside as
// pieces of the line cover it.
class SideDrawer {
 public:
  SideDrawer(const Pen& pen, double tolerance)
      : pen_(pen),
        half_(pen.width / 2),
        most_angle_(2 * std::acos(1 - std::min(tolerance / half_, 0.3))) {}

  // The points must differ from the ones before them.
  manifold::Polygons Draw(const Line& line) const {
    const std::vector<Point>& points = line.points;
    const std::vector<Point> back(points.rbegin(), points.rend());
    if (points.size() == 1) {
      return Spot(points.front());
    }
    if (line.is_closed && points.size() > 2) {
      return {ClosedSide(points), ClosedSide(back)};
    }
    manifold::SimplePolygon loop;
    OpenSide(points, loop);
    OpenSide(back, loop);
    return {std::move(loop)};
  }

 private:
  // What a line without a length leaves.
  manifold::Polygons Spot(Point at) const {
    if (pen_.cap == Cap::kButt) {
      return {};
    }
    if (pen_.cap == Cap::kRound) {
      manifold::SimplePolygon loop = {at + Point{half_, 0}};
      Turn(at, {half_, 0}, 2 * kPi, loop);
      return {std::move(loop)};
    }
    return {{at + Point{-half_, -half_}, at + Point{half_, -half_}, at + Point{half_, half_},
             at + Point{-half_, half_}}};
  }

  // To the right, which is outside for a line that goes around counterclockwise.
  Point SideOf(Point from, Point to) const {
    const Point along = (to - from) / Length(to - from);
    return Point{along.y, -along.x} * half_;
  }

  // Points around `center` between the start and the end of an arc.
  void Turn(Point center, Point from, double angle, manifold::SimplePolygon& loop) const {
    const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(angle) / most_angle_)));
    for (int i = 1; i < steps; ++i) {
      const double part = angle * i / steps;
      loop.push_back(center + from * std::cos(part) + Point{-from.y, from.x} * std::sin(part));
    }
  }

  void Corner(Point at, Point before, Point after, manifold::SimplePolygon& loop) const {
    loop.push_back(at + before);
    const double cross = Cross(before, after);
    const double dot = Dot(before, after);
    const double square = half_ * half_;
    // Where a line goes straight back, rounding must not hide its end.
    const bool turns_away = cross < 0 && dot > square * (1e-9 - 1);
    if (turns_away) {
      loop.push_back(at);
    } else if (pen_.join == Join::kRound) {
      Turn(at, before, std::atan2(std::abs(cross), dot), loop);
    } else if (pen_.join == Join::kMiter) {
      // One over the sine of half the angle between the lines, squared.
      const double miter = 2 * square / (square + dot);
      if (square + dot > square * 1e-9 && miter <= pen_.miter_limit * pen_.miter_limit) {
        loop.push_back(at + (before + after) * (miter / 2));
      }
    }
    loop.push_back(at + after);
  }

  manifold::SimplePolygon ClosedSide(const std::vector<Point>& points) const {
    manifold::SimplePolygon loop;
    const std::size_t count = points.size();
    for (std::size_t i = 0; i < count; ++i) {
      const Point before = points[(i + count - 1) % count];
      const Point after = points[(i + 1) % count];
      Corner(points[i], SideOf(before, points[i]), SideOf(points[i], after), loop);
    }
    return loop;
  }

  // Ends with the cap at the last point.
  void OpenSide(const std::vector<Point>& points, manifold::SimplePolygon& loop) const {
    loop.push_back(points[0] + SideOf(points[0], points[1]));
    for (std::size_t i = 1; i + 1 < points.size(); ++i) {
      Corner(points[i], SideOf(points[i - 1], points[i]), SideOf(points[i], points[i + 1]), loop);
    }
    const Point end = points.back();
    const Point side = SideOf(points[points.size() - 2], end);
    loop.push_back(end + side);
    if (pen_.cap == Cap::kRound) {
      Turn(end, side, kPi, loop);
    } else if (pen_.cap == Cap::kSquare) {
      const Point along = {-side.y, side.x};
      loop.push_back(end + side + along);
      loop.push_back(end - side + along);
    }
  }

  const Pen& pen_;
  double half_;
  double most_angle_;
};

Line WithoutRepeats(const Line& line) {
  Line result{{}, line.is_closed};
  std::ranges::unique_copy(line.points, std::back_inserter(result.points));
  while (line.is_closed && result.points.size() > 1 &&
         result.points.front() == result.points.back()) {
    result.points.pop_back();
  }
  return result;
}

std::vector<Line> Dashed(const Line& line, const Pen& pen) {
  // Finer dashes than this are a mistake, and would take forever.
  constexpr double kMostDashes = 100000;
  double period = 0;
  for (const double dash : pen.dashes) {
    period += dash;
  }
  std::vector<Point> points = line.points;
  if (line.is_closed) {
    points.push_back(points.front());
  }
  double length = 0;
  for (std::size_t i = 1; i < points.size(); ++i) {
    length += Length(points[i] - points[i - 1]);
  }
  const auto count = static_cast<double>(pen.dashes.size());
  if (!(period > 0) || !(length > 0) || length / period * count > kMostDashes) {
    return {line};
  }
  // Which dash or gap the line starts in, and how much of it is left.
  double offset = std::fmod(pen.dash_offset, period);
  offset += offset < 0 ? period : 0;
  std::size_t dash = 0;
  while (offset >= pen.dashes[dash] && dash + 1 < pen.dashes.size()) {
    offset -= pen.dashes[dash];
    ++dash;
  }
  double left = std::max(pen.dashes[dash] - offset, 0.0);
  std::vector<Line> result;
  if (dash % 2 == 0) {
    result.push_back({{points.front()}, false});
  }
  for (std::size_t i = 1; i < points.size(); ++i) {
    const Point from = points[i - 1];
    const double step = Length(points[i] - from);
    double done = 0;
    while (step - done > left) {
      done += left;
      const Point at = from + (points[i] - from) * (done / step);
      if (dash % 2 == 0) {
        result.back().points.push_back(at);
      }
      dash = (dash + 1) % pen.dashes.size();
      left = pen.dashes[dash];
      if (dash % 2 == 0) {
        result.push_back({{at}, false});
      }
    }
    left -= step - done;
    if (dash % 2 == 0) {
      result.back().points.push_back(points[i]);
    }
  }
  return result;
}

}  // namespace

manifold::Polygons Outline(const std::vector<Line>& lines, const Pen& pen, double tolerance) {
  manifold::Polygons result;
  if (!(pen.width > 0)) {
    return result;
  }
  const SideDrawer drawer(pen, tolerance);
  const auto draw = [&](const Line& line) {
    std::ranges::move(drawer.Draw(WithoutRepeats(line)), std::back_inserter(result));
  };
  for (const Line& line : lines) {
    // A lone move draws nothing.
    if (line.points.size() < 2 && !line.is_closed) {
      continue;
    }
    if (pen.dashes.empty()) {
      draw(line);
    } else {
      std::ranges::for_each(Dashed(line, pen), draw);
    }
  }
  return result;
}

}  // namespace mulciber_svg
