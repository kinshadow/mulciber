#ifndef MULCIBER_CORE_DOCUMENT_MEASURE_H_
#define MULCIBER_CORE_DOCUMENT_MEASURE_H_

#include <functional>
#include <optional>

#include "core/document/document.h"
#include "core/geometry/mesh_features.h"
#include "core/geometry/nearest.h"

namespace mulciber {

// How much there is of what will be printed. Parts that lie in each other count twice, and what
// negative parts take away isn't subtracted.
struct Amounts {
  double area_mm2 = 0;
  double volume_mm3 = 0;  // Means nothing for meshes that aren't closed.
  bool has_negative_parts = false;
};
[[nodiscard]] Amounts MeasureAmounts(const Scene& scene, const Selection& selection);

// One of the two things to measure between: a feature, or a whole object.
struct MeasuredThing {
  Feature feature;                   // If `object` is empty.
  std::optional<InstanceId> object;  // Must be in the scene.
};

struct Measurement {
  // The shortest line between them. For a hole, from its middle.
  NearestPoints nearest;
  // Between parallel faces, however far they are beside each other.
  std::optional<double> between_planes_mm;
  // The way that a person reads it: 90 between the sides of a box, and 0 if they are parallel.
  // Nothing if one of them has no direction, or both only by being round.
  std::optional<double> angle_degrees;
};

// `should_stop` is asked now and then, and may be empty. Nothing if it said so. May take long for
// objects. Can be called from any thread.
[[nodiscard]] std::optional<Measurement> MeasureBetween(
    const Scene& scene, const MeasuredThing& first, const MeasuredThing& second,
    const std::function<bool()>& should_stop = {});

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_MEASURE_H_
