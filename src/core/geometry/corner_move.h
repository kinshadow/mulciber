#ifndef MULCIBER_CORE_GEOMETRY_CORNER_MOVE_H_
#define MULCIBER_CORE_GEOMETRY_CORNER_MOVE_H_

#include <array>

#include "core/geometry/vector.h"

namespace mulciber {

// At the edge of a blade, the place where both faces meet again is far away. It is not followed
// farther than this many times the distance.
inline constexpr double kFarthestCorner = 8;

// Finds where a corner goes, so that each face around it moves by the same distance.
class CornerMove {
 public:
  // The normal has length 1, or is 0 if it isn't known.
  void Add(const Vec3d& normal, double weight);

  // For a distance of 1.
  Vec3d Solve() const;

 private:
  Vec3d Times(const Vec3d& v) const;

  std::array<std::array<double, 3>, 3> squares_ = {};
  Vec3d sum_;
  double weight_ = 0;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_CORNER_MOVE_H_
