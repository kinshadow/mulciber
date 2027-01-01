#ifndef MULCIBER_CORE_DOCUMENT_MESH_EDIT_H_
#define MULCIBER_CORE_DOCUMENT_MESH_EDIT_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh_elements.h"
#include "core/geometry/nearest.h"
#include "core/geometry/solids.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// For editing the mesh of one part. See docs/mesh-editing.md.

// The part of one copy. As all copies of an object share their parts, a change shows on all.
struct EditedPart {
  InstanceId copy;
  std::size_t part = 0;

  friend bool operator==(const EditedPart&, const EditedPart&) = default;
};

// Null if it isn't there.
[[nodiscard]] const Part* FindPart(const Scene& scene, const EditedPart& place);
// From the mesh to the world. The part must be there.
[[nodiscard]] Matrix4 WorldOf(const Scene& scene, const EditedPart& place);

// Only this part of this copy, in the same place, as the first part of the first copy of the only
// object. For looking what is under the pointer. Nothing if it isn't there.
[[nodiscard]] std::optional<Scene> WithNothingElse(const Scene& scene, const EditedPart& place);

// Makes a copy an object of its own, right after the one that it was a copy of. Nothing if it is
// the only one.
[[nodiscard]] std::optional<Scene> WithCopyAlone(const Scene& scene, const InstanceId& copy,
                                                 ObjectId new_id);

// Runs a mesh operation on a part. Colors and painting stay on what is left of the surface. It is a
// plain mesh afterwards, and not text or a shape with sizes. If it fails, `where` gets the
// triangles where it could not be done, as far as that is known.
[[nodiscard]] std::variant<ChangedObjects, ObjectChangeError> WithOperation(
    const Scene& scene, const EditedPart& place, std::string_view operation,
    const MeshSelection& selection, const OperationSettings& settings, SolidProgress& progress,
    MemoryBudget& memory, std::vector<std::uint32_t>* where = nullptr);

// The element at a point on a triangle: that triangle or its shell, or what is nearest of its
// vertices and edges. kNone if there is none. `world` goes from the mesh to the world, which the
// point is in.
[[nodiscard]] std::uint32_t ElementAt(const MeshElements& elements, ElementKind kind,
                                      std::uint32_t triangle, const Vec3d& point,
                                      const Matrix4& world);

// The edges of a box around them. For showing what is selected if it has no border.
[[nodiscard]] std::vector<std::array<Vec3d, 2>> BoxAround(std::span<const Facet> facets);

// How selected elements are shown, in the world. If there are too many vertices or edges to show
// one by one, they are shown as the triangles between them.
struct ElementLook {
  static constexpr std::size_t kMostPoints = 20'000;
  static constexpr std::size_t kMostLines = 200'000;

  std::vector<Facet> facets;  // Of triangles and shells.
  // Edges, or the border of the triangles. What is closed has none, so there it is their sharp
  // edges, or a box around them.
  std::vector<std::array<Vec3d, 2>> lines;
  std::vector<Vec3d> points;  // Vertices.
};
[[nodiscard]] ElementLook LookOf(const MeshElements& elements, const ElementSet& set,
                                 const Matrix4& world);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_MESH_EDIT_H_
