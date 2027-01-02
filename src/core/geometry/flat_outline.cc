#include "core/geometry/flat_outline.h"

#include <manifold/cross_section.h>
#include <manifold/manifold.h>
#include <manifold/polygon.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <limits>
#include <numbers>
#include <utility>

namespace mulciber {
namespace {

constexpr double kOverlapMm = 0.1;     // As for text.
constexpr double kToleranceMm = 0.01;  // How far lines may be from an arc.
constexpr double kFarthestMm = 10000;
constexpr double kSmallestMm = 0.01;
constexpr double kLargestBulge = 1000;
constexpr std::size_t kMostShapes = 1000;
constexpr std::size_t kMostSteps = 100000;

// Each solid and each hole may have this many pieces around it.
int PiecesOf(double radius, double radians) {
  constexpr double kFewest = 32;
  constexpr double kMost = 1000;
  const double angle = 2 * std::acos(1 - std::min(kToleranceMm / std::max(radius, 1e-9), 1.0));
  const double around = std::clamp(2 * std::numbers::pi / angle, kFewest, kMost);
  return std::max(1, static_cast<int>(std::ceil(around * radians / (2 * std::numbers::pi))));
}

FlatPoint OnCircle(const FlatPoint& middle, double radius, double radians) {
  return {middle.x + (radius * std::cos(radians)), middle.y + (radius * std::sin(radians))};
}

// Without its start, and with its end.
void AddStep(std::vector<FlatPoint>& points, const FlatPoint& from, const FlatStep& step) {
  const double distance = DistanceOf(from, step.end);
  if (step.bulge != 0 && distance > 0) {
    const double radians = 4 * std::atan(step.bulge);
    const double radius = RadiusOf(distance, step.bulge);
    // From the middle of the straight line to that of the circle, to the left of the way.
    const double side = (1 - (step.bulge * step.bulge)) / (4 * step.bulge);
    const FlatPoint middle = {((from.x + step.end.x) / 2) - ((step.end.y - from.y) * side),
                              ((from.y + step.end.y) / 2) + ((step.end.x - from.x) * side)};
    const double start = std::atan2(from.y - middle.y, from.x - middle.x);
    const int pieces = PiecesOf(radius, std::abs(radians));
    for (int i = 1; i < pieces; ++i) {
      points.push_back(OnCircle(middle, radius, start + (radians * i / pieces)));
    }
  }
  points.push_back(step.end);
}

manifold::Polygons PolygonOf(const FlatShape& shape) {
  manifold::SimplePolygon result;
  for (const FlatPoint& point : PointsAlong(shape)) {
    result.push_back({point.x, point.y});
  }
  return {result};
}

// In the order in which they were drawn.
manifold::Polygons Together(const std::vector<FlatShape>& shapes) {
  // Away with corners that lie so close that they become one when they are stored.
  constexpr double kFinestMm = 0.001;
  manifold::CrossSection all;
  for (const FlatShape& shape : shapes) {
    const auto area = manifold::CrossSection::NonZero(PolygonOf(shape));
    all = shape.is_hole ? all - area : all + area;
  }
  return all.Simplify(kFinestMm).ToPolygons();
}

struct Solid {
  std::vector<Vec3d> corners;
  std::vector<Triangle> triangles;
};

std::optional<Solid> ToSolid(const manifold::Manifold& solid) {
  if (solid.Status() != manifold::Manifold::Error::NoError) {
    return std::nullopt;
  }
  const manifold::MeshGL64 output = solid.GetMeshGL64();
  Solid result;
  result.corners.reserve(output.NumVert());
  for (std::size_t i = 0; i < output.vertProperties.size(); i += output.numProp) {
    result.corners.push_back(
        {output.vertProperties[i], output.vertProperties[i + 1], output.vertProperties[i + 2]});
  }
  result.triangles.reserve(output.NumTri());
  for (std::size_t i = 0; i < output.triVerts.size(); i += 3) {
    result.triangles.push_back({static_cast<std::uint32_t>(output.triVerts[i]),
                                static_cast<std::uint32_t>(output.triVerts[i + 1]),
                                static_cast<std::uint32_t>(output.triVerts[i + 2])});
  }
  return result;
}

std::optional<Solid> Raised(const manifold::Polygons& area, const FlatOutline& outline) {
  const double more = outline.is_on_face ? kOverlapMm : 0;
  auto result = ToSolid(manifold::Manifold::Extrude(area, outline.depth_mm + more));
  if (result) {
    const double lowest = outline.use == OutlineUse::kCut ? -outline.depth_mm : -more;
    for (Vec3d& corner : result->corners) {
      corner.z += lowest;
    }
  }
  return result;
}

std::variant<Solid, OutlineFault> Turned(const manifold::Polygons& area,
                                         const FlatOutline& outline) {
  // x becomes the distance from the axis, and y the way along it.
  manifold::Polygons half = area;
  double nearest = std::numeric_limits<double>::infinity();
  double farthest = -nearest;
  for (manifold::SimplePolygon& loop : half) {
    for (manifold::vec2& point : loop) {
      if (outline.is_axis_level) {
        std::swap(point.x, point.y);
      }
      point.x -= outline.axis_mm;
      nearest = std::min(nearest, point.x);
      farthest = std::max(farthest, point.x);
    }
  }
  constexpr double kTouchesMm = 0.001;
  if (nearest < -kTouchesMm && farthest > kTouchesMm) {
    return OutlineFault::kCrossesAxis;
  }
  const double side = farthest > kTouchesMm ? 1 : -1;
  for (manifold::SimplePolygon& loop : half) {
    for (manifold::vec2& point : loop) {
      point.x = std::max(point.x * side, 0.0);
    }
  }
  const double radius = std::max(std::abs(nearest), std::abs(farthest));
  // A multiple of four has a corner on each axis, which gives exact sizes.
  const int pieces = (PiecesOf(radius, 2 * std::numbers::pi) + 3) / 4 * 4;
  // Exchanging and mirroring may have turned the loops around.
  auto made =
      ToSolid(manifold::Manifold::Revolve(manifold::CrossSection::NonZero(half).ToPolygons(),
                                          {.segments = pieces}, outline.turn_degrees));
  if (!made) {
    return OutlineFault::kFailed;
  }
  Solid result = *std::move(made);
  if (!outline.is_on_face) {
    const double lowest =
        result.corners.empty() ? 0 : std::ranges::min(result.corners, {}, &Vec3d::z).z;
    for (Vec3d& corner : result.corners) {
      corner = {corner.x * side, corner.y * side, corner.z - lowest};
    }
    return result;
  }
  // Starts in the plane, and goes up from there.
  for (Vec3d& corner : result.corners) {
    const double away = outline.axis_mm + (corner.x * side);
    corner =
        outline.is_axis_level ? Vec3d{corner.z, away, corner.y} : Vec3d{away, corner.z, corner.y};
  }
  if ((side > 0) != outline.is_axis_level) {
    for (Triangle& triangle : result.triangles) {
      std::swap(triangle[1], triangle[2]);
    }
  }
  return result;
}

bool IsNear(double value) { return std::abs(value) <= kFarthestMm; }  // False for NaN too.

bool IsNear(const FlatPoint& point) { return IsNear(point.x) && IsNear(point.y); }

double DistanceToLine(const FlatPoint& place, const FlatPoint& a, const FlatPoint& b) {
  const double x = b.x - a.x;
  const double y = b.y - a.y;
  const double square = (x * x) + (y * y);
  const double part =
      square > 0 ? std::clamp((((place.x - a.x) * x) + ((place.y - a.y) * y)) / square, 0.0, 1.0)
                 : 0;
  return DistanceOf(place, {a.x + (x * part), a.y + (y * part)});
}

double DistanceToEdge(const FlatPoint& place, const std::vector<FlatPoint>& loop) {
  double result = std::numeric_limits<double>::infinity();
  for (std::size_t i = 0; i < loop.size(); ++i) {
    result = std::min(result, DistanceToLine(place, loop[i], loop[(i + 1) % loop.size()]));
  }
  return result;
}

bool IsInside(const FlatPoint& place, const std::vector<FlatPoint>& loop) {
  bool result = false;
  for (std::size_t i = 0; i < loop.size(); ++i) {
    const FlatPoint& a = loop[i];
    const FlatPoint& b = loop[(i + 1) % loop.size()];
    if ((a.y > place.y) != (b.y > place.y) &&
        place.x < a.x + ((b.x - a.x) * (place.y - a.y) / (b.y - a.y))) {
      result = !result;
    }
  }
  return result;
}

bool EndsAtStart(const FlatShape& path) {
  return !path.steps.empty() && path.steps.back().end == path.place;
}

}  // namespace

double DistanceOf(const FlatPoint& a, const FlatPoint& b) {
  return std::hypot(b.x - a.x, b.y - a.y);
}

FlatOutline Corrected(FlatOutline outline) {
  outline.depth_mm = std::clamp(outline.depth_mm, kSmallestMm, kFarthestMm);
  outline.turn_degrees = std::clamp(outline.turn_degrees, 1.0, 360.0);
  outline.axis_mm = std::clamp(outline.axis_mm, -kFarthestMm, kFarthestMm);
  const auto move_near = [](FlatPoint& point) {
    point.x = std::clamp(point.x, -kFarthestMm, kFarthestMm);
    point.y = std::clamp(point.y, -kFarthestMm, kFarthestMm);
  };
  for (FlatShape& shape : outline.shapes) {
    move_near(shape.place);
    for (FlatStep& step : shape.steps) {
      move_near(step.end);
      step.bulge = std::clamp(step.bulge, -kLargestBulge, kLargestBulge);
    }
    if (shape.kind != FlatShape::Kind::kPath) {
      shape.width = std::clamp(shape.width, kSmallestMm, kFarthestMm);
    }
    if (shape.kind == FlatShape::Kind::kRectangle) {
      shape.height = std::clamp(shape.height, kSmallestMm, kFarthestMm);
      shape.corner = std::clamp(shape.corner, 0.0, std::min(shape.width, shape.height) / 2);
    }
  }
  return outline;
}

bool IsValid(const FlatOutline& outline) {
  if (outline.shapes.size() > kMostShapes || !std::isfinite(outline.depth_mm) ||
      !std::isfinite(outline.turn_degrees) || !std::isfinite(outline.axis_mm)) {
    return false;
  }
  std::size_t steps = 0;
  for (const FlatShape& shape : outline.shapes) {
    steps += shape.steps.size();
    if (!IsNear(shape.place) || !IsNear(shape.width) || !IsNear(shape.height) ||
        !IsNear(shape.corner) || steps > kMostSteps ||
        std::ranges::any_of(shape.steps, [](const FlatStep& step) {
          return !IsNear(step.end) || !std::isfinite(step.bulge);
        })) {
      return false;
    }
  }
  return Corrected(outline) == outline;
}

std::vector<FlatPoint> PointsAlong(const FlatShape& shape) {
  constexpr double kQuarter = std::numbers::pi / 2;
  std::vector<FlatPoint> result;
  if (shape.kind == FlatShape::Kind::kCircle) {
    const double radius = shape.width / 2;
    const int pieces = (PiecesOf(radius, 4 * kQuarter) + 3) / 4 * 4;
    result.reserve(static_cast<std::size_t>(pieces));
    for (int i = 0; i < pieces; ++i) {
      result.push_back(OnCircle(shape.place, radius, 4 * kQuarter * i / pieces));
    }
  } else if (shape.kind == FlatShape::Kind::kRectangle) {
    const double x = (shape.width / 2) - shape.corner;
    const double y = (shape.height / 2) - shape.corner;
    const std::array middles = {FlatPoint{x, y}, FlatPoint{-x, y}, FlatPoint{-x, -y},
                                FlatPoint{x, -y}};
    const int pieces = shape.corner > 0 ? PiecesOf(shape.corner, kQuarter) : 0;
    for (std::size_t i = 0; i < middles.size(); ++i) {
      const FlatPoint middle = {shape.place.x + middles.at(i).x, shape.place.y + middles.at(i).y};
      for (int piece = 0; piece <= pieces; ++piece) {
        const double part = pieces > 0 ? static_cast<double>(piece) / pieces : 0;
        const FlatPoint point =
            OnCircle(middle, shape.corner, kQuarter * (static_cast<double>(i) + part));
        if (result.empty() || result.back() != point) {
          result.push_back(point);
        }
      }
    }
  } else {
    result.push_back(shape.place);
    FlatPoint from = shape.place;
    for (const FlatStep& step : shape.steps) {
      AddStep(result, from, step);
      from = step.end;
    }
  }
  if (result.size() > 1 && result.front() == result.back()) {
    result.pop_back();
  }
  return result;
}

std::variant<MeshPtr, OutlineFault> MakeOutline(const FlatOutline& outline) {
  try {
    const manifold::Polygons area = Together(outline.shapes);
    if (area.empty()) {
      return OutlineFault::kEmpty;
    }
    Solid solid;
    if (outline.use == OutlineUse::kTurn) {
      auto turned = Turned(area, outline);
      if (const auto* const fault = std::get_if<OutlineFault>(&turned)) {
        return *fault;
      }
      solid = std::get<Solid>(std::move(turned));
    } else {
      auto raised = Raised(area, outline);
      if (!raised) {
        return OutlineFault::kFailed;
      }
      solid = *std::move(raised);
    }
    if (solid.triangles.empty()) {
      return OutlineFault::kEmpty;
    }
    std::vector<Vec3f> vertices;
    vertices.reserve(solid.corners.size());
    for (const Vec3d& corner : solid.corners) {
      vertices.push_back(ToFloat(corner));
    }
    auto mesh = Mesh::Create(std::move(vertices), std::move(solid.triangles));
    if (auto* const made = std::get_if<MeshPtr>(&mesh)) {
      return std::move(*made);
    }
  } catch (const std::exception&) {
    return OutlineFault::kFailed;
  }
  return OutlineFault::kFailed;
}

std::vector<std::array<FlatPoint, 3>> FilledAreas(const std::vector<FlatShape>& shapes) {
  std::vector<std::array<FlatPoint, 3>> result;
  try {
    const manifold::Polygons area = Together(shapes);
    std::vector<FlatPoint> corners;
    for (const manifold::SimplePolygon& loop : area) {
      for (const manifold::vec2& point : loop) {
        corners.push_back({point.x, point.y});
      }
    }
    for (const auto& triangle : manifold::Triangulate(area)) {
      result.push_back({corners[static_cast<std::size_t>(triangle[0])],
                        corners[static_cast<std::size_t>(triangle[1])],
                        corners[static_cast<std::size_t>(triangle[2])]});
    }
  } catch (const std::exception&) {
    result.clear();
  }
  return result;
}

std::vector<FlatPoint> CornersOf(const FlatShape& shape) {
  const FlatPoint& at = shape.place;
  const double x = shape.width / 2;
  const double y = shape.height / 2;
  switch (shape.kind) {
    case FlatShape::Kind::kRectangle:
      return {
          {at.x - x, at.y - y}, {at.x + x, at.y - y}, {at.x + x, at.y + y}, {at.x - x, at.y + y}};
    case FlatShape::Kind::kCircle:
      return {{at.x + x, at.y}, {at.x, at.y + x}, {at.x - x, at.y}, {at.x, at.y - x}};
    case FlatShape::Kind::kPath:
      break;
  }
  std::vector<FlatPoint> result = {at};
  result.reserve(shape.steps.size() + 1);
  for (const FlatStep& step : shape.steps) {
    result.push_back(step.end);
  }
  if (EndsAtStart(shape)) {
    result.pop_back();
  }
  return result;
}

std::optional<OutlineGrip> GripAt(const std::vector<FlatShape>& shapes, const FlatPoint& place,
                                  double reach_mm) {
  std::optional<OutlineGrip> result;
  double best = reach_mm;
  for (std::size_t i = shapes.size(); i-- > 0;) {
    const std::vector<FlatPoint> corners = CornersOf(shapes[i]);
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
      const double distance = DistanceOf(place, corners[corner]);
      if (distance < best) {
        best = distance;
        result = {i, corner};
      }
    }
  }
  if (result) {
    return result;
  }
  std::optional<OutlineGrip> area;
  for (std::size_t i = shapes.size(); i-- > 0;) {
    const std::vector<FlatPoint> loop = PointsAlong(shapes[i]);
    const double distance = DistanceToEdge(place, loop);
    if (distance < best) {
      best = distance;
      result = {i, std::nullopt};
    }
    if (!area && IsInside(place, loop)) {
      area = {i, std::nullopt};
    }
  }
  return result ? result : area;
}

FlatShape WithCornerAt(FlatShape shape, std::size_t corner, const FlatPoint& place) {
  if (shape.kind == FlatShape::Kind::kCircle) {
    shape.width = 2 * DistanceOf(shape.place, place);
  } else if (shape.kind == FlatShape::Kind::kRectangle) {
    const FlatPoint other = CornersOf(shape).at((corner + 2) % 4);
    shape.place = {(other.x + place.x) / 2, (other.y + place.y) / 2};
    shape.width = std::abs(place.x - other.x);
    shape.height = std::abs(place.y - other.y);
  } else if (corner == 0) {
    if (EndsAtStart(shape)) {
      shape.steps.back().end = place;
    }
    shape.place = place;
  } else if (corner <= shape.steps.size()) {
    shape.steps[corner - 1].end = place;
  }
  return shape;
}

FlatShape Moved(FlatShape shape, double x, double y) {
  const auto move = [x, y](FlatPoint& point) { point = {point.x + x, point.y + y}; };
  const bool is_closed = EndsAtStart(shape);
  move(shape.place);
  for (FlatStep& step : shape.steps) {
    move(step.end);
  }
  if (is_closed) {
    shape.steps.back().end = shape.place;
  }
  return shape;
}

double BulgeThrough(const FlatPoint& start, const FlatPoint& middle, const FlatPoint& end) {
  const double to_start_x = start.x - middle.x;
  const double to_start_y = start.y - middle.y;
  const double to_end_x = end.x - middle.x;
  const double to_end_y = end.y - middle.y;
  const double cross = (to_start_x * to_end_y) - (to_start_y * to_end_x);
  const double dot = (to_start_x * to_end_x) + (to_start_y * to_end_y);
  constexpr double kFlat = 1e-9;
  if (std::abs(cross) <=
      kFlat * (std::hypot(to_start_x, to_start_y) * std::hypot(to_end_x, to_end_y))) {
    return 0;
  }
  // The angle there is half of what the arc leaves of the circle.
  const double angle = std::atan2(cross, dot);
  const double radians =
      angle > 0 ? -2 * (std::numbers::pi - angle) : 2 * (std::numbers::pi + angle);
  return std::clamp(std::tan(radians / 4), -kLargestBulge, kLargestBulge);
}

double RadiusOf(double distance, double bulge) {
  return bulge == 0 ? 0 : distance * (1 + (bulge * bulge)) / (4 * std::abs(bulge));
}

double BulgeWithRadius(double distance, double radius, double old_bulge) {
  if (distance <= 0) {
    return old_bulge;
  }
  const double ratio = std::max(2 * radius / distance, 1.0);
  const double root = std::sqrt((ratio * ratio) - 1);
  const double size = std::abs(old_bulge) > 1 ? ratio + root : 1 / (ratio + root);
  return std::clamp(old_bulge < 0 ? -size : size, -kLargestBulge, kLargestBulge);
}

}  // namespace mulciber
