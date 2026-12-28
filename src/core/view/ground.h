#ifndef MULCIBER_CORE_VIEW_GROUND_H_
#define MULCIBER_CORE_VIEW_GROUND_H_

#include <functional>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/vector.h"
#include "core/view/camera.h"
#include "core/view/handles.h"

namespace mulciber {

// The endless grid is a rectangle that moves with the camera and fades before its edge, so it needs
// no more triangles far away than near.
struct GroundPatch {
  Matrix4 place;  // From a square of 1 by 1 to the world.
  double size_mm = 0;
  // Where the middle of the patch is on the grid. A whole number of large steps is left out, so
  // that the numbers stay small enough for a graphics card.
  double grid_x_mm = 0;
  double grid_y_mm = 0;
};

// `frame` has the origin and the axes, which have length 1. `normal` tells which way the grid lies,
// by the axis that is square to it.
[[nodiscard]] GroundPatch PatchOfGrid(const Camera& camera, const Matrix4& frame, Axis normal,
                                      double step_mm);
// Its middle line is on an axis, and is where its second coordinate on the grid is 0.
[[nodiscard]] GroundPatch PatchOfAxis(const Camera& camera, const Matrix4& frame, Axis axis);

// The smallest step of a grid that is easy to see at the target: `unit_mm` times a power of 10.
[[nodiscard]] double VisibleStep(const Camera& camera, const ViewSize& size, double unit_mm);

struct AxisLabel {
  Axis axis = Axis::kX;
  bool is_letter = false;  // The name of the axis, at its far end.
  double distance_mm = 0;  // From the origin.
  double x = 0;            // The top left corner in the view, in points.
  double y = 0;
};
// A part of the view, in points.
struct ViewArea {
  double left = 0;
  double top = 0;
  double right = 0;
  double bottom = 0;
};

// Distances at round multiples of `step_mm`, and at finer ones down to `smallest_mm` where there is
// room. None is cut off, on another one or in one of the `covered` areas. `size_of` tells how large
// the text of a label is.
[[nodiscard]] std::vector<AxisLabel> LabelsOfAxes(
    const Camera& camera, const ViewSize& size, const Matrix4& frame, double step_mm,
    double smallest_mm, const std::function<ViewSize(const AxisLabel&)>& size_of,
    const std::vector<ViewArea>& covered = {});

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_GROUND_H_
