#ifndef MULCIBER_CORE_DOCUMENT_DIMENSIONS_H_
#define MULCIBER_CORE_DOCUMENT_DIMENSIONS_H_

#include <array>
#include <cstddef>
#include <optional>

#include "core/document/document.h"
#include "core/document/measure.h"
#include "core/geometry/nearest.h"
#include "core/geometry/vector.h"

namespace mulciber {

// Measurements that stay in view, and follow the objects (DT16).

// What one shows now, in the world.
struct DimensionLine {
  NearestPoints line;
  // From the end of the line to the face that it measures to, if that is beside it.
  std::optional<std::array<Vec3d, 2>> extension;

  double Length() const { return line.Distance(); }
};
// Nothing if an end is hidden or not there.
[[nodiscard]] std::optional<DimensionLine> LineOf(const Scene& scene, const Dimension& dimension);

// `copy` must be in the scene. `place` and `outward` are in the world, and `outward` is 0 if it
// isn't on a face. Looks at all triangles of the object.
[[nodiscard]] DimensionEnd MakeDimensionEnd(const Scene& scene, const InstanceId& copy,
                                            const Vec3d& place, const Vec3d& outward = {});

// Between two things that were measured. The owners are the copies that were clicked.
[[nodiscard]] Dimension DimensionBetween(const Scene& scene, const std::array<Feature, 2>& things,
                                         const std::array<InstanceId, 2>& owners,
                                         const Measurement& measurement);
// The length of an edge, or the diameter of a hole, a pin or a circle. Nothing for other things.
[[nodiscard]] std::optional<Dimension> DimensionOf(const Scene& scene, const Feature& thing,
                                                   const InstanceId& owner);

// Whether both ends are at the surface of their objects.
[[nodiscard]] bool IsAttached(const Scene& scene, const Dimension& dimension);

// `after` was made from `before`. Its dimensions stay with what they measured, also if that is now
// in another object, or a primitive has another size. Those whose place is gone are left out.
[[nodiscard]] Scene WithDimensionsFollowing(const Scene& before, Scene after);

[[nodiscard]] Scene WithDimension(const Scene& scene, const Dimension& dimension);
[[nodiscard]] Scene WithoutDimension(const Scene& scene, std::size_t index);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_DIMENSIONS_H_
