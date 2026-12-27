#ifndef MULCIBER_CORE_DOCUMENT_PRINTED_SURFACE_H_
#define MULCIBER_CORE_DOCUMENT_PRINTED_SURFACE_H_

#include <vector>

#include "core/document/document.h"
#include "core/geometry/nearest.h"

namespace mulciber {

// Adds the triangles of all parts of an object that will be printed, after `to_place` was applied
// to it. Seen from outside, their corners go counterclockwise, also if that mirrors, or if a mesh
// is inside out. Holes aren't taken away.
void AddPrintedSurface(const Object& object, const Matrix4& to_place, std::vector<Facet>& facets);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PRINTED_SURFACE_H_
