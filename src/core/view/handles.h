#ifndef MULCIBER_CORE_VIEW_HANDLES_H_
#define MULCIBER_CORE_VIEW_HANDLES_H_

#include <array>
#include <optional>
#include <span>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/snap_levels.h"
#include "core/geometry/vector.h"
#include "core/view/camera.h"

namespace mulciber {

// The handles for moving, turning and scaling what is selected. Their size on the screen is always
// the same.

enum class ArrangeTool { kMove, kRotate, kScale };

enum class Handle { kX, kY, kZ, kPlate };  // kPlate moves along x and y at once.

// Handles consist of lines, both for drawing and for finding the one under the pointer.
struct HandleLine {
  Handle handle = Handle::kX;
  Vec3d from;
  Vec3d to;
};

// The size of the view on the screen, in points.
struct ViewSize {
  double width = 1;
  double height = 1;

  double aspect_ratio() const { return width / height; }

  friend bool operator==(const ViewSize&, const ViewSize&) = default;
};

// How many millimeters a point of the view is at this distance.
[[nodiscard]] double MillimetersPerPoint(const Camera& camera, const Vec3d& place,
                                         const ViewSize& size);

// How long handles are, in millimeters, so that they have the usual size on the screen.
[[nodiscard]] double HandleLength(const Camera& camera, const Vec3d& pivot, const ViewSize& size);

// `frame` has the pivot and the axes, as in MakeFrames(). Each handle has the letter of its axis,
// so that they don't differ only in color.
[[nodiscard]] std::vector<HandleLine> MakeHandles(ArrangeTool tool, const Camera& camera,
                                                  const Matrix4& frame, double length);

// The nearest handle within a few points of a place in the view, which is in points too.
// Of those that lie on each other, the first in `lines`.
[[nodiscard]] std::optional<Handle> HandleAt(std::span<const HandleLine> lines,
                                             const Camera& camera, const ViewSize& size, double x,
                                             double y);

// Movements go in these steps. 0 means that any amount is possible.
struct Snapping {
  double distance_mm = 0;
  double angle_degrees = 0;
  double scale = 0;
  // Moving goes to the lines of a grid instead, by the lower end, the middle or the upper end of
  // `moved`. Only for handles along the axes of the world.
  struct Grid {
    Bounds moved;
    Vec3d origin;
    double step_mm = 0;
  };
  std::optional<Grid> grid = std::nullopt;
  // Moving goes to other objects first, if one is near enough. Also only along the axes of the
  // world.
  struct Others {
    const SnapLevels* levels = nullptr;  // Must not be null.
    Bounds moved;
    double reach_mm = 0;
  };
  std::optional<Others> others = std::nullopt;
};

// Changes a movement so that the lower end, the middle or the upper end of what is moved comes to a
// line of the grid, whichever is nearest. All are along one axis.
[[nodiscard]] double SnappedToGrid(double low, double high, double movement, double origin,
                                   double step);

// One drag of a handle, from pressing the button to releasing it.
class HandleDrag {
 public:
  // `length` is that of the handles. `start` goes through the point that was pressed.
  HandleDrag(ArrangeTool tool, Handle handle, const Matrix4& frame, double length,
             const Ray& start);

  // Follows the pointer. Where it can't, such as beyond the horizon, nothing changes.
  void MoveTo(const Ray& ray, const Snapping& snapping);

  // The movement in millimeters, along each axis of the frame.
  const Vec3d& movement() const { return movement_; }
  // For each axis, what the movement snapped to in another object.
  const std::array<std::optional<LevelSnap>, 3>& snaps() const { return snaps_; }
  // For ArrangeTool::kRotate, in degrees.
  double angle() const { return angle_; }
  // For ArrangeTool::kScale, 1 at first.
  double factor() const { return factor_; }

  // What to do to the selection, inside its frames. With `proportional`, scaling is the same for
  // all axes.
  Matrix4 Change(bool proportional) const;

  ArrangeTool tool() const { return tool_; }
  Handle handle() const { return handle_; }

 private:
  // Before any snapping, along the axes of the frame. Nothing where the pointer can't be followed.
  std::optional<Vec3d> MovementTo(const Ray& ray) const;
  void MoveObjectsTo(const Ray& ray, const Snapping& snapping);
  // How far along its axis `ray` passes. Nothing if they are nearly parallel.
  std::optional<double> AlongAxis(const Ray& ray) const;
  // Where `ray` goes through the plane at the pivot that `normal` is square to.
  std::optional<Vec3d> OnPlane(const Ray& ray, const Vec3d& normal) const;
  // The angle that `ray` points at, in degrees from where the drag began.
  std::optional<double> AngleOf(const Ray& ray) const;

  ArrangeTool tool_;
  Handle handle_;
  Matrix4 frame_;
  Vec3d pivot_;
  Ray start_;
  Vec3d axis_;          // For kPlate, the one that is square to it.
  Vec3d start_radius_;  // From the pivot to where a ring was pressed.
  double length_ = 1;
  bool ring_is_flat_ = false;  // Seen so much from the side that its plane is of no use.
  Vec3d movement_;
  std::array<std::optional<LevelSnap>, 3> snaps_;
  double angle_ = 0;
  double factor_ = 1;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_HANDLES_H_
