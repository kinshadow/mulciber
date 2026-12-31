#ifndef MULCIBER_CORE_GEOMETRY_MESH_FAULTS_H_
#define MULCIBER_CORE_GEOMETRY_MESH_FAULTS_H_

#include <cstdint>
#include <span>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "core/geometry/mesh_elements.h"
#include "core/geometry/shell_facts.h"
#include "core/geometry/vector.h"

namespace mulciber {

// In the order in which they are best looked at.
enum class FaultKind {
  kHole,
  kCrowdedEdge,  // Shared by more than two triangles.
  kFlipped,      // Triangles that face another way than the rest of their shell.
  kInsideOut,    // A whole shell.
  kDuplicate,    // Triangles with the same corners as another.
  kFlat,         // Triangles without area.
  kCrossing,     // Triangles that pass through others.
};

// One place where something is wrong with a mesh, so that it can be selected and looked at.
struct FaultPlace {
  FaultKind kind = FaultKind::kHole;
  ElementKind element_kind = ElementKind::kEdge;
  std::vector<std::uint32_t> elements = {};  // Sorted. Never empty.
  // From where it is seen best, in the mesh and of any length. Zero if all sides are alike.
  Vec3d facing = {};
};

// Finds the places of what the report counts, by their kind and then the largest first. What hangs
// together by a vertex is one place, except for holes, which are those of the report. `report` and
// `shells` must be about the same mesh. Can be called from any thread.
[[nodiscard]] std::vector<FaultPlace> FindFaults(const MeshElements& elements,
                                                 const MeshReport& report,
                                                 std::span<const ShellFacts> shells);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_MESH_FAULTS_H_
