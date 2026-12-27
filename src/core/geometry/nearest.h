#ifndef MULCIBER_CORE_GEOMETRY_NEAREST_H_
#define MULCIBER_CORE_GEOMETRY_NEAREST_H_

#include <array>
#include <functional>
#include <optional>
#include <span>

#include "core/geometry/vector.h"

namespace mulciber {

// Three corners. Where they lie on each other, it is only a line or a point.
using Facet = std::array<Vec3d, 3>;

// Where two things are nearest to each other. Both are the same place if they touch or cross.
struct NearestPoints {
  Vec3d on_first;
  Vec3d on_second;

  double Distance() const { return Length(on_second - on_first); }
};

[[nodiscard]] NearestPoints NearestOf(const Facet& a, const Facet& b);

// The same for many, which are surfaces and not solids: something inside a closed surface isn't at
// distance 0. Off by no more than a millionth of the size. Nothing if one of them is empty, or if
// `should_stop` said so, which is asked now and then and may be empty. Can be called from any
// thread.
[[nodiscard]] std::optional<NearestPoints> NearestOf(std::span<const Facet> a,
                                                     std::span<const Facet> b,
                                                     const std::function<bool()>& should_stop = {});

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_NEAREST_H_
