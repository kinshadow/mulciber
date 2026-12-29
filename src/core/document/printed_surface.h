#ifndef MULCIBER_CORE_DOCUMENT_PRINTED_SURFACE_H_
#define MULCIBER_CORE_DOCUMENT_PRINTED_SURFACE_H_

#include <optional>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/nearest.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Adds the triangles of all parts of an object that will be printed, after `to_place` was applied
// to it. Seen from outside, their corners go counterclockwise, also if that mirrors, or if a mesh
// is inside out. Holes aren't taken away.
void AddPrintedSurface(const Object& object, const Matrix4& to_place, std::vector<Facet>& facets);

// Whether the triangles of a closed mesh look inward.
[[nodiscard]] bool IsInsideOut(const Mesh& mesh);

struct PrintedSolid {
  std::vector<Facet> facets;
  // False if a part isn't closed. Then parts can lie in each other, and holes aren't taken away.
  bool is_solid = true;
};
// The same as one solid, with holes taken away. Nothing if it was canceled. May take long, and can
// run in any thread. An object with only one part isn't checked, so `is_solid` is true for it.
[[nodiscard]] std::optional<PrintedSolid> FindPrintedSolid(const Object& object,
                                                           const Matrix4& to_place,
                                                           SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PRINTED_SURFACE_H_
