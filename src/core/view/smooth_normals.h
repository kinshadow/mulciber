#ifndef MULCIBER_CORE_VIEW_SMOOTH_NORMALS_H_
#define MULCIBER_CORE_VIEW_SMOOTH_NORMALS_H_

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// A direction in a form that is small enough to have one for each corner. The numbers go from 0 to
// 254, for -1 to 1. The last is 255, or 0 if there is no direction, so that the surface is flat.
using PackedNormal = std::array<std::uint8_t, 4>;

[[nodiscard]] PackedNormal Pack(const Vec3d& direction);

// The directions that make a surface look round (VI13), for each corner of each triangle.
using SmoothNormals = std::vector<std::array<PackedNormal, 3>>;
using SmoothNormalsPtr = std::shared_ptr<const SmoothNormals>;

// Edges that bend by more than this stay sharp.
inline constexpr double kSharpestSmoothBend = 30;

// Takes about a second for 5 million triangles. Can be called from any thread.
[[nodiscard]] SmoothNormals MakeSmoothNormals(const Mesh& mesh);

// The direction at a point of a triangle. `weights` say how near each corner is.
[[nodiscard]] PackedNormal MixedNormal(const std::array<PackedNormal, 3>& corners,
                                       const std::array<double, 3>& weights);

struct ShadedVertex {
  Vec3f position;
  PackedNormal normal = {};

  friend bool operator==(const ShadedVertex&, const ShadedVertex&) = default;
};

// For drawing. The vertices of the mesh come first and in their order. After them are more of
// those where a sharp edge needs several directions.
struct ShadedSurface {
  std::vector<ShadedVertex> vertices;
  std::vector<Triangle> triangles;
};

[[nodiscard]] ShadedSurface MakeShadedSurface(const Mesh& mesh, const SmoothNormals& normals);
// The triangles are those of the mesh.
[[nodiscard]] std::vector<ShadedVertex> FlatVertices(const Mesh& mesh);

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_SMOOTH_NORMALS_H_
