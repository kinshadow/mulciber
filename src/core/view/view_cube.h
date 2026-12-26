#ifndef MULCIBER_CORE_VIEW_VIEW_CUBE_H_
#define MULCIBER_CORE_VIEW_VIEW_CUBE_H_

#include <array>
#include <optional>
#include <vector>

#include "core/geometry/vector.h"
#include "core/view/camera.h"

namespace mulciber {

// A small cube that shows which way the camera faces. Its middle is at 0, its faces are 1 away from
// there, and it is seen without perspective. Places in its picture are measured from the middle in
// the same unit, with y going down. Nothing is farther than kCubeRadius from the middle.
inline constexpr double kCubeRadius = 1.7320508075688772;

// A face, edge or corner of the cube: the direction from the middle, with -1, 0 or 1 for each axis.
// At least one isn't 0.
struct CubeSpot {
  int x = 0;
  int y = 0;
  int z = 0;

  friend bool operator==(const CubeSpot&, const CubeSpot&) = default;
};

// Part of a face as it is seen, from the top left clockwise as the text on the face goes.
struct CubeArea {
  CubeSpot face;
  std::array<ViewPoint, 4> corners;
};

// The faces that are seen.
std::vector<CubeArea> CubeFaces(const Camera& camera);

// What is at this place of the picture, or nothing beside the cube.
std::optional<CubeSpot> CubeSpotAt(const Camera& camera, const ViewPoint& place);

// The parts of the faces that belong to `spot`.
std::vector<CubeArea> CubeAreasOf(const Camera& camera, const CubeSpot& spot);

// Turns `camera` around `pivot`, so that `spot` is in front.
void TurnTo(Camera& camera, const CubeSpot& spot, const Vec3d& pivot);

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_VIEW_CUBE_H_
