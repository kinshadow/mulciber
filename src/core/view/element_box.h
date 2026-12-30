#ifndef MULCIBER_CORE_VIEW_ELEMENT_BOX_H_
#define MULCIBER_CORE_VIEW_ELEMENT_BOX_H_

#include <optional>

#include "core/geometry/mesh_elements.h"
#include "core/geometry/vector.h"
#include "core/view/camera.h"
#include "core/view/pick.h"
#include "core/view/tilted_plane.h"

namespace mulciber {

// The elements of a mesh that are completely inside a part of the view. `world` goes from the mesh
// to the world. What `cut` takes away isn't there. Those that the mesh itself hides count only with
// `is_through`. How exact that is
// depends on the size of the box: something may be taken that is hidden by less than about a
// thousandth of it.
[[nodiscard]] ElementSet ElementsInside(const MeshElements& elements, ElementKind kind,
                                        const Matrix4& world, const Camera& camera,
                                        double aspect_ratio, const ViewBox& box, bool is_through,
                                        const std::optional<Cut>& cut = {});

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_ELEMENT_BOX_H_
