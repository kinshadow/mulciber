#ifndef MULCIBER_CORE_GEOMETRY_OPEN_SHELLS_H_
#define MULCIBER_CORE_GEOMETRY_OPEN_SHELLS_H_

#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/sides.h"

namespace mulciber {

// The shells of a mesh that aren't closed, all facing away from the side that is hollow. That is
// where such a surface bends to, since most are the outside of something.
struct OpenShells {
  std::vector<std::uint32_t> triangles;  // Their numbers in the mesh.
  // For each of these, its corners in the order that lets it face as said.
  std::vector<Triangle> corners;
  // For each triangle of the mesh, the number of its shell.
  std::vector<std::uint32_t> shells;
  // Those of shells that have only one side, like a strip that is turned over once before its ends
  // are joined. Nothing can be behind them.
  std::vector<std::uint32_t> one_sided;
};

// Only shells with one of the triangles in `chosen`, or all if that is empty. `across` is from
// SideTable. `size` is how many millimeters one unit along each axis is. `check` is called now and
// then, and may throw to end this.
[[nodiscard]] OpenShells FindOpenShells(const Mesh& mesh, std::span<const Side> across,
                                        std::span<const std::uint32_t> chosen, const Vec3d& size,
                                        MemoryBudget& memory, const std::function<void()>& check);

// For showing where something would be added: a place in the middle of these shells, and the
// direction to the hollow side there, with length 1.
struct HollowSide {
  Vec3d place;
  Vec3d direction = {0, 0, -1};
};
[[nodiscard]] HollowSide HollowSideOf(const Mesh& mesh, const OpenShells& shells);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_OPEN_SHELLS_H_
