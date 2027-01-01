#ifndef MULCIBER_CORE_DOCUMENT_SAVED_SELECTION_H_
#define MULCIBER_CORE_DOCUMENT_SAVED_SELECTION_H_

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/mesh_elements.h"
#include "core/geometry/triangle_source.h"

namespace mulciber {

// A selection in a mesh that the user gave a name. See "Selecting" in docs/mesh-editing.md.
struct SavedSelection {
  // What it was in a mesh from before the last changes.
  struct Earlier {
    std::weak_ptr<const Mesh> mesh;
    ElementKind kind = ElementKind::kTriangle;
    std::vector<std::uint32_t> elements = {};
  };

  int id = 0;
  std::string name;
  ElementSet elements;                // In the mesh as it is now. Empty if nothing of it is left.
  std::vector<Earlier> earlier = {};  // The newest is last.
};

// What has become of a selection after the mesh was changed. `sources` are those of the triangles
// of `after`, or empty if they aren't known. Then only what is in the same place is found.
[[nodiscard]] ElementSet CarriedOver(const ElementSet& set, const MeshElements& before,
                                     const MeshElements& after,
                                     std::span<const TriangleSource> sources);

// The same for saved ones. Those that were known in the new mesh already, as after undoing, are
// again what they were.
[[nodiscard]] std::vector<SavedSelection> CarriedOver(std::vector<SavedSelection> saved,
                                                      const MeshElements& before,
                                                      const MeshElements& after,
                                                      std::span<const TriangleSource> sources);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_SAVED_SELECTION_H_
