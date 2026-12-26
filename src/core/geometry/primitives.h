#ifndef MULCIBER_CORE_GEOMETRY_PRIMITIVES_H_
#define MULCIBER_CORE_GEOMETRY_PRIMITIVES_H_

#include <cstddef>

#include "core/geometry/mesh.h"

namespace mulciber {

// The numbers are used in the user interface.
enum class PrimitiveShape {
  kBox,
  kCylinder,
  kCone,
  kPyramid,
  kSphere,
  kWedge,
  kPrism,  // With six sides.
  kTetrahedron,
  kTorus,
  kTube,
};
inline constexpr std::size_t kPrimitiveShapeCount = 10;

// The settings that a simple shape is made from. Lengths are in millimeters.
struct Primitive {
  PrimitiveShape shape = PrimitiveShape::kBox;
  Vec3d size{20, 20, 20};
  double wall = 0;  // Only for a tube, and 0 for all others.
  int sides = 0;    // How many flat sides stand for a round one. 0 if the shape has none.

  friend bool operator==(const Primitive&, const Primitive&) = default;
};

// What a new one is like.
[[nodiscard]] Primitive DefaultPrimitive(PrimitiveShape shape);

// The nearest settings that give a solid. All numbers must be finite.
[[nodiscard]] Primitive Corrected(Primitive primitive);

// False if any number is not finite, or if Corrected() would change something.
[[nodiscard]] bool IsValid(const Primitive& primitive);

// All meshes below stand on z = 0, with the middle on the z axis.

// Needs valid settings.
[[nodiscard]] MeshPtr MakePrimitive(const Primitive& primitive);

// Sizes must be positive and finite.
[[nodiscard]] MeshPtr MakeBox(const Vec3d& size);

// Made of `rings` bands from pole to pole, each divided into `segments`. Needs at least 2 rings and
// 3 segments. Has 2 * segments * (rings - 1) triangles.
[[nodiscard]] MeshPtr MakeSphere(double radius, std::size_t segments, std::size_t rings);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_PRIMITIVES_H_
