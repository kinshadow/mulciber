#ifndef MULCIBER_CORE_VIEW_PICK_H_
#define MULCIBER_CORE_VIEW_PICK_H_

#include <optional>

#include "core/document/document.h"
#include "core/view/camera.h"

namespace mulciber {

// The nearest point of any object that the ray meets, from either side of a surface. Looks at every
// triangle of the parts whose bounds it meets.
std::optional<Vec3d> Pick(const Scene& scene, const Ray& ray);

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_PICK_H_
