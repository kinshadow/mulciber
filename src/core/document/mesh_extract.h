#ifndef MULCIBER_CORE_DOCUMENT_MESH_EXTRACT_H_
#define MULCIBER_CORE_DOCUMENT_MESH_EXTRACT_H_

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/document/mesh_edit.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh_elements.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Takes some of the triangles of a part, and makes objects or parts of them. See "Extracting" in
// docs/mesh-editing.md.

struct ExtractOptions {
  bool keeps_original = false;  // The part stays as it is.
  bool divides = false;         // One for each group that isn't connected to the others.
  // Fills the openings that are made by this, on both sides. Those that were there stay.
  bool closes = false;
};

struct ExtractedParts {
  static constexpr std::size_t kMost = 1'000;

  std::optional<Part> rest;  // Nothing if the part stays as it is.
  std::vector<Part> pieces;  // In the same place in the object as the part.
};

// `elements` are those of the mesh of `part`, and `triangles` are of these. May take long, and can
// run in any thread. Colors and painting go along.
[[nodiscard]] std::variant<ExtractedParts, ObjectChangeError> Extract(
    const Part& part, const MeshElements& elements, const ElementSet& triangles,
    const ExtractOptions& options, SolidProgress& progress, MemoryBudget& memory);

// Puts them in the scene that they are from, with a name. New objects come right after the old one,
// and have as many copies. New parts come right after the old one, too.
[[nodiscard]] Scene WithExtracted(const Scene& scene, const EditedPart& place,
                                  ExtractedParts extracted, bool as_parts, const std::string& name,
                                  const std::function<ObjectId()>& new_id);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_MESH_EXTRACT_H_
