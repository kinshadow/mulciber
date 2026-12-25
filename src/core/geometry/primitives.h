#ifndef MULCIBER_CORE_GEOMETRY_PRIMITIVES_H_
#define MULCIBER_CORE_GEOMETRY_PRIMITIVES_H_

#include <cstddef>

#include "core/geometry/mesh.h"

namespace mulciber {

// All primitives stand on z = 0, centered on the z axis. Sizes are in millimeters, and must be
// positive and finite.

MeshPtr MakeBox(const Vec3d& size);

// Made of `rings` bands from pole to pole, each divided into `segments`. Needs at least 2 rings and
// 3 segments. Has 2 * segments * (rings - 1) triangles.
MeshPtr MakeSphere(double radius, std::size_t segments, std::size_t rings);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_PRIMITIVES_H_
