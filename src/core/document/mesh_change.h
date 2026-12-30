#ifndef MULCIBER_CORE_DOCUMENT_MESH_CHANGE_H_
#define MULCIBER_CORE_DOCUMENT_MESH_CHANGE_H_

#include <cstddef>
#include <optional>

#include "core/geometry/mesh_elements.h"
#include "core/geometry/vector.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// Between what the user selects and wants in the world, and what mesh operations need. In all of
// these, `world` goes from the mesh to the world.

// By the numbers of the mesh. Shells become triangles.
[[nodiscard]] MeshSelection ForOperation(const MeshElements& elements, const ElementSet& set);
// The other way. What is of another kind is converted.
[[nodiscard]] ElementSet FromOperation(const MeshElements& elements, const MeshSelection& selection,
                                       ElementKind kind);

// For the operation move_vertices. `change` is in the world. What hangs together with the selection
// follows less and less, up to `reach_mm` away. Nothing if the part is flat.
[[nodiscard]] std::optional<OperationSettings> SettingsForMoving(const Matrix4& world,
                                                                 const Matrix4& change,
                                                                 double reach_mm);

// What is pulled out of a mesh when this is selected, with the operation extrude.
struct ToExtrude {
  MeshSelection selection;
  // For vertices without a triangle or an open edge between them.
  bool makes_tips = false;
  // A piece of a surface with nothing beside it, which can become a solid.
  bool is_sheet = false;
  // Edges that already have two triangles. A strip there is a fault.
  std::size_t closed_edges = 0;
  // Where the surface looks there, on average, with length 1. Up if it looks everywhere.
  Vec3d normal = {0, 0, 1};
};
[[nodiscard]] ToExtrude FindToExtrude(const MeshElements& elements, const ElementSet& set,
                                      const Matrix4& world);

struct ExtrudeRequest {
  Vec3d move;               // In the world.
  double own_way_mm = 0;    // Each corner along its own direction, outwards.
  double tip_mm = 1;        // The size of the face that is made around a single corner.
  bool makes_solid = true;  // If it is a sheet.
};
[[nodiscard]] std::optional<OperationSettings> SettingsForExtruding(const Matrix4& world,
                                                                    const ExtrudeRequest& request);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_MESH_CHANGE_H_
