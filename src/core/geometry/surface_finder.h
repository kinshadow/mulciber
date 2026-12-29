#ifndef MULCIBER_CORE_GEOMETRY_SURFACE_FINDER_H_
#define MULCIBER_CORE_GEOMETRY_SURFACE_FINDER_H_

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/mesh.h"
#include "core/geometry/nearest.h"

namespace mulciber {

struct NearestPlace {
  double distance = std::numeric_limits<double>::infinity();
  Vec3d point;
  std::uint32_t facet = 0;  // Which one it is on.
};

[[nodiscard]] Vec3d NearestOnFacet(const Vec3d& p, const Facet& facet);

// Answers how far points are from a surface. Once made, it can be asked from several threads.
class SurfaceFinder {
 public:
  explicit SurfaceFinder(const Mesh& mesh) : SurfaceFinder(mesh.vertices(), mesh.triangles()) {}
  SurfaceFinder(std::span<const Vec3f> vertices, std::span<const Triangle> triangles);

  // While it is made.
  static std::uint64_t EstimateBytes(std::size_t triangle_count) {
    return std::uint64_t{triangle_count} * (sizeof(Facet) + sizeof(Box)) +
           BoxTree::EstimateBytes(triangle_count);
  }

  // Only right if it is nearer than `limit`.
  NearestPlace NearestTo(const Vec3d& p,
                         double limit = std::numeric_limits<double>::infinity()) const;

  // Some facet that is no farther than `reach`, not always the nearest. Much quicker, above all if
  // `guess` is one. Nothing if there is none.
  std::optional<std::uint32_t> FindWithin(const Vec3d& p, double reach, std::uint32_t guess) const;

  // One for each triangle, in the same order.
  std::span<const Facet> facets() const { return facets_; }
  const BoxTree& tree() const { return tree_; }

 private:
  std::vector<Facet> facets_;
  BoxTree tree_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SURFACE_FINDER_H_
