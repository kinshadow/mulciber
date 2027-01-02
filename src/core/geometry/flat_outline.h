#ifndef MULCIBER_CORE_GEOMETRY_FLAT_OUTLINE_H_
#define MULCIBER_CORE_GEOMETRY_FLAT_OUTLINE_H_

#include <array>
#include <cstddef>
#include <optional>
#include <variant>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// A place on the plane that is drawn on, in millimeters.
struct FlatPoint {
  double x = 0;
  double y = 0;

  friend bool operator==(const FlatPoint&, const FlatPoint&) = default;
};

[[nodiscard]] double DistanceOf(const FlatPoint& a, const FlatPoint& b);

// From the end of the one before. A bulge of 0 is a straight line. Otherwise it is an arc, and the
// bulge is the tangent of a quarter of its angle: 1 is half a circle. Above 0, it goes
// counterclockwise.
struct FlatStep {
  FlatPoint end;
  double bulge = 0;

  friend bool operator==(const FlatStep&, const FlatStep&) = default;
};

// A closed shape that someone has drawn.
struct FlatShape {
  enum class Kind { kRectangle, kCircle, kPath };
  Kind kind = Kind::kRectangle;
  // The middle, or where a path starts.
  FlatPoint place = {};
  double width = 0;   // The diameter of a circle.
  double height = 0;  // Only of a rectangle.
  double corner = 0;  // The radius of its corners.
  // Only of a path. If the last step doesn't end at the start, a straight line closes it.
  std::vector<FlatStep> steps = {};
  // Takes away from what was drawn before it.
  bool is_hole = false;

  friend bool operator==(const FlatShape&, const FlatShape&) = default;
};

enum class OutlineUse { kRaise, kCut, kTurn };

// Shapes on a plane, and the solid that they become. Part::outline keeps it, so that it can be
// changed later.
struct FlatOutline {
  std::vector<FlatShape> shapes;
  OutlineUse use = OutlineUse::kRaise;
  double depth_mm = 10;
  // On the surface of an object, so it goes a little into it, or a cut goes over it.
  bool is_on_face = false;
  // For turning: the axis is the line x = axis_mm, or y = axis_mm if it is level.
  double turn_degrees = 360;
  bool is_axis_level = false;
  double axis_mm = 0;

  friend bool operator==(const FlatOutline&, const FlatOutline&) = default;
};

// The nearest outline that can be used. All numbers must be finite.
[[nodiscard]] FlatOutline Corrected(FlatOutline outline);

// False if a number is not finite or too large, there is far too much, or Corrected() would change
// something.
[[nodiscard]] bool IsValid(const FlatOutline& outline);

// The corners of the shape, with arcs as many short lines. The last one isn't the first again.
[[nodiscard]] std::vector<FlatPoint> PointsAlong(const FlatShape& shape);

enum class OutlineFault {
  kEmpty,        // Nothing is left, or nothing was drawn.
  kCrossesAxis,  // There is something on both sides of the axis.
  kFailed,
};

// The solid, in the coordinates of the plane, whose z axis points out of it. Needs a valid outline.
// What is turned on no face stands on the plane, with its axis upright through the plane's origin.
[[nodiscard]] std::variant<MeshPtr, OutlineFault> MakeOutline(const FlatOutline& outline);

// All shapes together as a flat surface, as corners of triangles. Empty if nothing is left.
[[nodiscard]] std::vector<std::array<FlatPoint, 3>> FilledAreas(
    const std::vector<FlatShape>& shapes);

// For drawing and changing them.

// What can be dragged: a corner, or the whole shape.
struct OutlineGrip {
  std::size_t shape = 0;
  std::optional<std::size_t> corner;  // In CornersOf().

  friend bool operator==(const OutlineGrip&, const OutlineGrip&) = default;
};

// Of a rectangle, counterclockwise from the lower left. Of a circle, four places on it. Of a path,
// its start and where each step ends, except at the start.
[[nodiscard]] std::vector<FlatPoint> CornersOf(const FlatShape& shape);

// What is nearest: first corners, then lines, and then the area, of what was drawn last.
[[nodiscard]] std::optional<OutlineGrip> GripAt(const std::vector<FlatShape>& shapes,
                                                const FlatPoint& place, double reach_mm);

// The opposite corner of a rectangle stays, and the middle of a circle.
[[nodiscard]] FlatShape WithCornerAt(FlatShape shape, std::size_t corner, const FlatPoint& place);
[[nodiscard]] FlatShape Moved(FlatShape shape, double x, double y);

// The bulge of an arc that goes through `middle`. 0 if the three are on a line.
[[nodiscard]] double BulgeThrough(const FlatPoint& start, const FlatPoint& middle,
                                  const FlatPoint& end);
// Of an arc between places with this distance. 0 if it is straight.
[[nodiscard]] double RadiusOf(double distance, double bulge);
// Keeps the side, and whether it is more than half a circle. The radius is at least half the
// distance.
[[nodiscard]] double BulgeWithRadius(double distance, double radius, double old_bulge);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_FLAT_OUTLINE_H_
