#include "core/view/handles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

namespace mulciber {
namespace {

constexpr double kDegreesPerRadian = 180 / std::numbers::pi;

Axis AxisOf(Handle handle) {
  switch (handle) {
    case Handle::kX:
      return Axis::kX;
    case Handle::kY:
      return Axis::kY;
    case Handle::kZ:
    case Handle::kPlate:
      break;
  }
  return Axis::kZ;
}

double Snapped(double value, double step) {
  return step > 0 ? std::round(value / step) * step : value;
}

// Draws the letters and other marks that always face the viewer.
class Marks {
 public:
  Marks(const Camera& camera, double length, std::vector<HandleLine>& lines)
      : lines_(lines), unit_(length) {
    const Matrix4 view = camera.ViewMatrix();
    right_ = {view.at(0, 0), view.at(0, 1), view.at(0, 2)};
    up_ = {view.at(1, 0), view.at(1, 1), view.at(1, 2)};
    toward_ = {view.at(2, 0), view.at(2, 1), view.at(2, 2)};
  }

  void Letter(Handle handle, const Vec3d& middle) {
    using Stroke = std::array<double, 4>;
    constexpr std::array<Stroke, 2> kLetterX = {{{-1, -1, 1, 1}, {-1, 1, 1, -1}}};
    constexpr std::array<Stroke, 3> kLetterY = {{{-1, 1, 0, 0}, {1, 1, 0, 0}, {0, 0, 0, -1}}};
    constexpr std::array<Stroke, 3> kLetterZ = {{{-1, 1, 1, 1}, {1, 1, -1, -1}, {-1, -1, 1, -1}}};
    std::span<const Stroke> strokes = kLetterX;
    if (handle == Handle::kY) {
      strokes = kLetterY;
    } else if (handle == Handle::kZ) {
      strokes = kLetterZ;
    }
    for (const Stroke& stroke : strokes) {
      Add(handle, middle, stroke, 0.045);
    }
  }

  void Square(Handle handle, const Vec3d& middle) {
    for (const std::array<double, 4>& side :
         {std::array{-1.0, -1.0, 1.0, -1.0}, std::array{1.0, -1.0, 1.0, 1.0},
          std::array{1.0, 1.0, -1.0, 1.0}, std::array{-1.0, 1.0, -1.0, -1.0}}) {
      Add(handle, middle, side, 0.05);
    }
  }

  void ArrowHead(Handle handle, const Vec3d& tip, const Vec3d& direction) {
    const Vec3d side = Cross(direction, toward_);
    if (Length(side) < 0.01) {
      return;  // Points straight at the viewer.
    }
    const Vec3d back = tip - direction * (0.14 * unit_);
    const Vec3d out = Normalized(side) * (0.06 * unit_);
    lines_.push_back({handle, tip, back + out});
    lines_.push_back({handle, tip, back - out});
    lines_.push_back({handle, back + out, back - out});
  }

 private:
  void Add(Handle handle, const Vec3d& middle, const std::array<double, 4>& stroke, double size) {
    const auto place = [&](double x, double y) {
      return middle + (right_ * x + up_ * y) * (size * unit_);
    };
    lines_.push_back({handle, place(stroke[0], stroke[1]), place(stroke[2], stroke[3])});
  }

  std::vector<HandleLine>& lines_;
  double unit_;
  Vec3d right_;
  Vec3d up_;
  Vec3d toward_;
};

// A point of the ring around `axis`.
Vec3d OnRing(const Matrix4& frame, Axis axis, double length, double degrees) {
  const Vec3d first = Direction(axis == Axis::kX ? Axis::kY : Axis::kX);
  return frame.TransformPoint(RotationAround(axis, degrees, {}).TransformPoint(first * length));
}

struct Point {
  double x = 0;
  double y = 0;
};

double DistanceToLine(const Point& p, const Point& a, const Point& b) {
  const double dx = b.x - a.x;
  const double dy = b.y - a.y;
  const double square = dx * dx + dy * dy;
  const double t =
      square > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / square, 0.0, 1.0) : 0;
  return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}

}  // namespace

double SnappedToGrid(double low, double high, double movement, double origin, double step) {
  if (!(step > 0)) {
    return movement;
  }
  std::optional<double> best;
  // The middle comes last, so that an edge wins if both are as near.
  for (const double point : {low, high, (low + high) / 2}) {
    const double place = point + movement - origin;
    const double change = std::round(place / step) * step - place;
    if (!best || std::abs(change) < std::abs(*best) - 1e-9) {
      best = change;
    }
  }
  return movement + best.value_or(0);
}

double MillimetersPerPoint(const Camera& camera, const Vec3d& place, const ViewSize& size) {
  const double depth = camera.projection == Projection::kOrthographic
                           ? camera.distance_mm
                           : -camera.ViewMatrix().TransformPoint(place).z;
  const double view_height =
      2 * std::tan(camera.vertical_field_degrees / kDegreesPerRadian / 2) * std::max(depth, 0.001);
  return view_height / std::max(size.height, 1.0);
}

double HandleLength(const Camera& camera, const Vec3d& pivot, const ViewSize& size) {
  constexpr double kPoints = 85;
  return MillimetersPerPoint(camera, pivot, size) * kPoints;
}

std::vector<HandleLine> MakeHandles(ArrangeTool tool, const Camera& camera, const Matrix4& frame,
                                    double length) {
  const Vec3d pivot = frame.TransformPoint({});
  std::vector<HandleLine> lines;
  Marks marks(camera, length, lines);
  for (const Handle handle : {Handle::kX, Handle::kY, Handle::kZ}) {
    const Axis axis = AxisOf(handle);
    if (tool == ArrangeTool::kRotate) {
      constexpr int kSides = 48;
      for (int i = 0; i < kSides; ++i) {
        lines.push_back({handle, OnRing(frame, axis, length, i * 360.0 / kSides),
                         OnRing(frame, axis, length, (i + 1) * 360.0 / kSides)});
      }
      marks.Letter(handle, OnRing(frame, axis, length * 1.12, 45));
      continue;
    }
    const Vec3d direction = frame.TransformVector(Direction(axis));
    const Vec3d tip = pivot + direction * length;
    lines.push_back({handle, pivot, tip});
    if (tool == ArrangeTool::kMove) {
      marks.ArrowHead(handle, tip, direction);
    } else {
      marks.Square(handle, tip);
    }
    marks.Letter(handle, pivot + direction * (length * 1.2));
  }
  if (tool == ArrangeTool::kMove) {
    const auto corner = [&](double x, double y) {
      return frame.TransformPoint(Vec3d{x, y, 0} * length);
    };
    lines.push_back({Handle::kPlate, corner(0.2, 0.2), corner(0.45, 0.2)});
    lines.push_back({Handle::kPlate, corner(0.45, 0.2), corner(0.45, 0.45)});
    lines.push_back({Handle::kPlate, corner(0.45, 0.45), corner(0.2, 0.45)});
    lines.push_back({Handle::kPlate, corner(0.2, 0.45), corner(0.2, 0.2)});
  }
  return lines;
}

std::optional<Handle> HandleAt(std::span<const HandleLine> lines, const Camera& camera,
                               const ViewSize& size, double x, double y) {
  constexpr double kReach = 7;
  constexpr double kClearlyNearer = 0.5;
  const Matrix4 view = camera.ViewMatrix();
  const auto seen = [&](const Vec3d& point) -> std::optional<Point> {
    const auto place = camera.Seen(view.TransformPoint(point), size.aspect_ratio());
    return place ? std::optional(Point{place->x * size.width, place->y * size.height})
                 : std::nullopt;
  };
  std::optional<Handle> result;
  double nearest = kReach;
  for (const HandleLine& line : lines) {
    const auto from = seen(line.from);
    const auto to = seen(line.to);
    if (!from || !to) {
      continue;
    }
    // Otherwise rounding would choose between handles that lie on each other.
    const double margin = result && result != line.handle ? kClearlyNearer : 0;
    if (const double distance = DistanceToLine({x, y}, *from, *to); distance < nearest - margin) {
      nearest = distance;
      result = line.handle;
    }
  }
  return result;
}

HandleDrag::HandleDrag(ArrangeTool tool, Handle handle, const Matrix4& frame, double length,
                       const Ray& start)
    : tool_(tool),
      handle_(handle),
      frame_(frame),
      pivot_(frame.TransformPoint({})),
      start_(start),
      axis_(frame.TransformVector(Direction(AxisOf(handle)))),
      length_(length) {
  if (tool != ArrangeTool::kRotate) {
    return;
  }
  constexpr double kFlattest = 0.2;
  ring_is_flat_ = std::abs(Dot(axis_, start.direction)) < kFlattest;
  // Seen from the side, the point of the ring that is nearest to the viewer was meant.
  const Vec3d back = start.direction * -1;
  start_radius_ = Normalized(back - axis_ * Dot(back, axis_) + Vec3d{1e-9, 1e-9, 1e-9}) * length;
  if (!ring_is_flat_) {
    if (const auto point = OnPlane(start, axis_); point && Length(*point - pivot_) > 0) {
      start_radius_ = *point - pivot_;
    }
  }
}

std::optional<double> HandleDrag::AlongAxis(const Ray& ray) const {
  const Vec3d between = pivot_ - ray.origin;
  const double cosine = Dot(axis_, ray.direction);
  const double square = 1 - cosine * cosine;
  if (square < 1e-4) {
    return std::nullopt;
  }
  return (cosine * Dot(ray.direction, between) - Dot(axis_, between)) / square;
}

std::optional<Vec3d> HandleDrag::OnPlane(const Ray& ray, const Vec3d& normal) const {
  const double slope = Dot(ray.direction, normal);
  if (std::abs(slope) < 0.02) {
    return std::nullopt;
  }
  const double distance = Dot(pivot_ - ray.origin, normal) / slope;
  return distance > 0 ? std::optional(ray.origin + ray.direction * distance) : std::nullopt;
}

std::optional<double> HandleDrag::AngleOf(const Ray& ray) const {
  if (ring_is_flat_) {
    // Along the line that touches the ring where it was pressed.
    const Vec3d along = Normalized(Cross(axis_, start_radius_));
    const Vec3d facing = Normalized(start_radius_);
    const Vec3d pressed = pivot_ + start_radius_;
    const auto across = [&](const Ray& any) {
      const double slope = Dot(any.direction, facing);
      const double distance =
          std::abs(slope) > 0.02 ? Dot(pressed - any.origin, facing) / slope : 0;
      return Dot(any.origin + any.direction * distance - pressed, along);
    };
    return (across(ray) - across(start_)) / length_ * kDegreesPerRadian;
  }
  const auto point = OnPlane(ray, axis_);
  if (!point) {
    return std::nullopt;
  }
  const Vec3d radius = *point - pivot_;
  return std::atan2(Dot(axis_, Cross(start_radius_, radius)), Dot(start_radius_, radius)) *
         kDegreesPerRadian;
}

std::optional<Vec3d> HandleDrag::MovementTo(const Ray& ray) const {
  if (handle_ == Handle::kPlate) {
    const auto from = OnPlane(start_, axis_);
    const auto to = OnPlane(ray, axis_);
    if (!from || !to) {
      return std::nullopt;
    }
    const Vec3d moved = *to - *from;
    return Vec3d{Dot(moved, frame_.TransformVector({1, 0, 0})),
                 Dot(moved, frame_.TransformVector({0, 1, 0})), 0};
  }
  const auto from = AlongAxis(start_);
  const auto to = AlongAxis(ray);
  return from && to ? std::optional(Direction(AxisOf(handle_)) * (*to - *from)) : std::nullopt;
}

void HandleDrag::MoveObjectsTo(const Ray& ray, const Snapping& snapping) {
  const auto pointed = MovementTo(ray);
  if (!pointed) {
    return;
  }
  movement_ = {};
  snaps_ = {};
  for (const Axis axis : {Axis::kX, Axis::kY, Axis::kZ}) {
    if (handle_ == Handle::kPlate ? axis == Axis::kZ : axis != AxisOf(handle_)) {
      continue;
    }
    const Vec3d along = Direction(axis);
    double movement = Dot(*pointed, along);
    const auto& others = snapping.others;
    const auto snap =
        others ? SnappedToLevel(*others->levels, others->moved, axis, movement, others->reach_mm)
               : std::nullopt;
    if (snap) {
      movement = snap->movement;
    } else if (const auto& grid = snapping.grid) {
      movement = SnappedToGrid(Dot(grid->moved.minimum, along), Dot(grid->moved.maximum, along),
                               movement, Dot(grid->origin, along), grid->step_mm);
    } else {
      movement = Snapped(movement, snapping.distance_mm);
    }
    snaps_.at(static_cast<std::size_t>(axis)) = snap;
    movement_ = movement_ + along * movement;
  }
}

void HandleDrag::MoveTo(const Ray& ray, const Snapping& snapping) {
  if (tool_ == ArrangeTool::kMove) {
    MoveObjectsTo(ray, snapping);
    return;
  }
  if (tool_ == ArrangeTool::kRotate) {
    if (const auto angle = AngleOf(ray)) {
      angle_ = Snapped(*angle, snapping.angle_degrees);
    }
    return;
  }
  const auto from = AlongAxis(start_);
  const auto to = AlongAxis(ray);
  if (!from || !to) {
    return;
  }
  // From the end of the handle, wherever on it the button was pressed.
  constexpr double kSmallest = 0.01;
  const double factor = Snapped(1 + (*to - *from) / length_, snapping.scale);
  factor_ = std::max(factor, std::max(kSmallest, snapping.scale));
}

Matrix4 HandleDrag::Change(bool proportional) const {
  switch (tool_) {
    case ArrangeTool::kMove:
      break;
    case ArrangeTool::kRotate:
      return RotationAround(AxisOf(handle_), angle_, {});
    case ArrangeTool::kScale: {
      const Vec3d one{1, 1, 1};
      return ScalingAround(
          proportional ? one * factor_ : one + Direction(AxisOf(handle_)) * (factor_ - 1), {});
    }
  }
  return Matrix4::Translation(movement_);
}

}  // namespace mulciber
