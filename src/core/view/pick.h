#ifndef MULCIBER_CORE_VIEW_PICK_H_
#define MULCIBER_CORE_VIEW_PICK_H_

#include <optional>

#include "core/document/document.h"
#include "core/view/camera.h"

namespace mulciber {

struct PickHit {
  Vec3d point;
  InstanceId instance;
  Vec3d normal;  // Of the triangle, with length 1, on the side that the ray comes from.
};

// The nearest point of any object that the ray meets, from either side of a surface. Looks at every
// triangle of the parts whose bounds it meets, except those of the copies in `hidden`.
std::optional<PickHit> Pick(const Scene& scene, const Ray& ray, const Selection& hidden = {});

// A part of the view, measured as in Camera::RayThrough().
struct ViewBox {
  double left = 0;
  double top = 0;
  double right = 1;
  double bottom = 1;
};

// The copies that are seen completely inside `box`, or would be if nothing were in front of them.
// Not those in `hidden`.
Selection FindInside(const Scene& scene, const Camera& camera, double aspect_ratio,
                     const ViewBox& box, const Selection& hidden = {});

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_PICK_H_
