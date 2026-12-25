#ifndef MULCIBER_CORE_GEOMETRY_BOOLEAN_H_
#define MULCIBER_CORE_GEOMETRY_BOOLEAN_H_

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

enum class BooleanOperation { kMerge, kSubtract, kIntersect };

enum class BooleanError {
  kFirstNotSolid,
  kSecondNotSolid,
  kTooLarge,
  kFailed,  // Something else, such as running out of memory.
};

// Which input triangle a new triangle lies on.
struct TriangleOrigin {
  bool from_second = false;
  std::uint32_t triangle = 0;

  friend bool operator==(const TriangleOrigin&, const TriangleOrigin&) = default;
};

struct BooleanResult {
  // Null when nothing is left, such as after intersecting shapes that don't touch.
  MeshPtr mesh;
  std::vector<TriangleOrigin> origins;  // One for each triangle of `mesh`.
};

// Combines two solids. Neither input is changed or repaired. May take long; can be called from any
// thread.
[[nodiscard]] std::variant<BooleanResult, BooleanError> Combine(const Mesh& first,
                                                                const Mesh& second,
                                                                BooleanOperation operation);

// The volume in cubic millimeters, or nothing if the mesh is not a solid.
[[nodiscard]] std::optional<double> SolidVolume(const Mesh& mesh);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_BOOLEAN_H_
