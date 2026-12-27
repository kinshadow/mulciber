#include "core/geometry/plane_section.h"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace mulciber {

std::optional<MeshPlane> PlaneForMesh(const Matrix4& world, const Vec3d& point,
                                      const Vec3d& normal) {
  const std::optional<Matrix4> to_local = world.Inverse();
  if (!to_local) {
    return std::nullopt;
  }
  // A normal follows the inverse of a transform the other way around, so that it stays square to
  // the plane also after uneven scaling.
  const Vec3d local{Dot(world.TransformVector({1, 0, 0}), normal),
                    Dot(world.TransformVector({0, 1, 0}), normal),
                    Dot(world.TransformVector({0, 0, 1}), normal)};
  return MeshPlane{local, Dot(local, to_local->TransformPoint(point))};
}

PlaneSides SidesOf(const Mesh& mesh, const MeshPlane& plane) {
  const double tolerance = Length(plane.normal) * 1e-6 * (1 + Length(mesh.bounds().size()));
  PlaneSides result;
  for (const Vec3f& vertex : mesh.vertices()) {
    const double height = plane.HeightOf(vertex);
    result.has_above = result.has_above || height > tolerance;
    result.has_below = result.has_below || height < -tolerance;
    if (result.is_cut()) {
      break;
    }
  }
  return result;
}

std::vector<std::array<Vec3d, 2>> SectionLines(const Mesh& mesh, const MeshPlane& plane) {
  // Each vertex is on one of two sides, so a triangle has either no side that is crossed or two.
  std::vector<std::uint8_t> is_above(mesh.vertices().size());
  for (std::size_t i = 0; i < is_above.size(); ++i) {
    is_above[i] = plane.HeightOf(mesh.vertices()[i]) >= 0 ? 1 : 0;
  }
  // Always from the lower end, so that both triangles at an edge get the same point.
  const auto crossing = [&](std::uint32_t a, std::uint32_t b) {
    if (is_above[a] != 0) {
      std::swap(a, b);
    }
    const Vec3f& low = mesh.vertices()[a];
    const Vec3f& high = mesh.vertices()[b];
    const double below = -plane.HeightOf(low);
    const double part = below / (below + plane.HeightOf(high));
    return ToDouble(low) + (ToDouble(high) - ToDouble(low)) * part;
  };
  std::vector<std::array<Vec3d, 2>> result;
  for (const Triangle& t : mesh.triangles()) {
    const int above = is_above[t[0]] + is_above[t[1]] + is_above[t[2]];
    if (above == 0 || above == 3) {
      continue;
    }
    // The corner that is alone on its side.
    std::size_t alone = 0;
    while ((is_above[t.at(alone)] != 0) != (above == 1)) {
      ++alone;
    }
    const std::array<Vec3d, 2> line = {crossing(t.at(alone), t.at((alone + 1) % 3)),
                                       crossing(t.at(alone), t.at((alone + 2) % 3))};
    if (line[0] != line[1]) {
      result.push_back(line);
    }
  }
  return result;
}

}  // namespace mulciber
