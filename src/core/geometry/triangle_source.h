#ifndef MULCIBER_CORE_GEOMETRY_TRIANGLE_SOURCE_H_
#define MULCIBER_CORE_GEOMETRY_TRIANGLE_SOURCE_H_

#include <cstdint>
#include <limits>

namespace mulciber {

// Where a triangle of a result comes from.
struct TriangleSource {
  static constexpr std::uint32_t kNew = std::numeric_limits<std::uint32_t>::max();

  std::uint32_t triangle = kNew;  // Of the mesh that went in.
  // It lies on the old one, but has other corners, or the same ones in another order.
  bool is_changed = false;

  friend bool operator==(const TriangleSource&, const TriangleSource&) = default;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_TRIANGLE_SOURCE_H_
