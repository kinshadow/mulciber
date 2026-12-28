#ifndef MULCIBER_CORE_GEOMETRY_FACE_GAPS_H_
#define MULCIBER_CORE_GEOMETRY_FACE_GAPS_H_

#include <variant>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/solids.h"

namespace mulciber {

// The edge of a hole in a flat face.
struct FaceHole {
  std::vector<Vec3d> outline;
  Vec3d middle;
  double area = 0;
};

// Two holes that meet where faces are joined.
struct HolePair {
  FaceHole first;
  FaceHole second;

  // Along the faces, how far the second would have to move to be in line with the first.
  Vec3d shift;
};

struct FaceGaps {
  std::vector<MeshPtr> fillings;  // One for each pair of faces.
  std::vector<HolePair> pairs;
  // Holes that the other solid covers.
  std::vector<FaceHole> covered_in_first;
  std::vector<FaceHole> covered_in_second;
};

// Solids that fill the space between two others, wherever flat faces of them look at each other and
// are no more than `largest_gap` apart. Each covers only what both faces cover, so that holes that
// meet stay open. They reach a little into both, so that merging all of them leaves no gap and no
// wall. Also found if the faces touch, but not where the solids overlap.
//
// Faces that lean toward each other by a few degrees count too, if all of their common part is near
// enough. Curved faces don't, except for flat pieces of them that are large.
//
// Also says which holes in these faces meet.
[[nodiscard]] std::variant<FaceGaps, SolidError> FillFaceGaps(const Mesh& first, const Mesh& second,
                                                              double largest_gap,
                                                              SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_FACE_GAPS_H_
