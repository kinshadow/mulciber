#ifndef MULCIBER_CORE_GEOMETRY_FLAT_FACES_H_
#define MULCIBER_CORE_GEOMETRY_FLAT_FACES_H_

#include <cstdint>
#include <span>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/sides.h"
#include "core/geometry/vector.h"

namespace mulciber {

// The flat faces of a solid, such as the six of a box. Each is made of triangles that are joined
// and lie in one plane.
struct FlatFaces {
  std::vector<std::uint32_t> numbers;               // For each triangle, its face.
  std::vector<std::vector<std::uint32_t>> members;  // For each face, its triangles.
  // For each face, its largest triangle, whose normal is the most exact.
  std::vector<std::uint32_t> largest;
};

// `normals` has one for each triangle, with length 1, or 0 if it has no area. Every edge needs two
// sides. Corners may be off the plane by `rounding_mm`.
[[nodiscard]] FlatFaces FindFlatFaces(std::span<const Vec3d> places,
                                      std::span<const Triangle> triangles,
                                      std::span<const Vec3d> normals, std::span<const Side> across,
                                      double rounding_mm);

// Corners on a straight edge between two faces, such as a Boolean operation leaves, after the ends
// of the edge have moved: puts them where they divide it as before.
void SpreadAlongEdges(const FlatFaces& faces, std::span<const Triangle> triangles,
                      std::span<const Side> across, std::span<const Vec3d> before,
                      std::span<Vec3d> places);

// Other triangles for a face with the same outline. `places` are where its corners are now.
// `normal` is the one of the plane, on the side from which the corners go counterclockwise. Empty
// if the outline crosses itself.
[[nodiscard]] std::vector<Triangle> FillFlatFace(const FlatFaces& faces, std::uint32_t face,
                                                 std::span<const Triangle> triangles,
                                                 std::span<const Side> across,
                                                 std::span<const Vec3d> places,
                                                 const Vec3d& normal);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_FLAT_FACES_H_
