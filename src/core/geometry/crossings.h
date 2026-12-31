#ifndef MULCIBER_CORE_GEOMETRY_CROSSINGS_H_
#define MULCIBER_CORE_GEOMETRY_CROSSINGS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// Where the surface of a mesh passes through itself.
struct Crossings {
  // The line along which two faces cross, for each pair of them.
  std::vector<std::array<Vec3f, 2>> lines;
  // The numbers of these two faces in the mesh.
  std::vector<std::array<std::uint32_t, 2>> triangles;
  bool has_more = false;  // There were too many, so the search was ended.
};

struct CrossingOptions {
  // The faces of the mesh face inward. Needed to tell overlapping from touching.
  bool is_inside_out = false;
  std::size_t max_lines = 100'000;
  // Asked now and then, if set. When it says true, the search ends without a result.
  std::function<bool()> should_stop;
};

// Surfaces that only touch don't count, such as a box that stands on another one. Differences of a
// millionth of the largest coordinate count as touching, since files are rounded. Solids that
// overlap with flush sides count, although their faces only meet at edges. Two faces that lie on
// each other aren't found, nor are crossings that lie exactly along an edge of both surfaces.
//
// Nothing if it was stopped. Can be called from any thread.
[[nodiscard]] std::optional<Crossings> FindCrossings(const Mesh& mesh,
                                                     const CrossingOptions& options = {});

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_CROSSINGS_H_
