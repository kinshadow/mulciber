#ifndef MULCIBER_CORE_DOCUMENT_OVERHANG_H_
#define MULCIBER_CORE_DOCUMENT_OVERHANG_H_

#include <optional>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/nearest.h"
#include "core/geometry/solids.h"

namespace mulciber {

// What is no higher than this above the ground lies on it, so it needs no support.
inline constexpr double kLyingMm = 0.05;

// How much of a surface looks down, and how steeply (VI7). Angles are between a face and the
// ground, as for the supports of Bambu Studio: 0° for a flat ceiling, and 90° for a wall.
class Overhangs {
 public:
  void Add(double degrees, double area_mm2);

  // Of all that is flatter than this. Exact to a tenth of a degree.
  double AreaFlatterThan(double degrees) const;

 private:
  std::vector<double> areas_;  // For each tenth of a degree.
};

// Holes are taken away first. What lies on the ground doesn't count. Nothing if it was canceled.
// May take long, and can run in any thread.
[[nodiscard]] std::optional<Overhangs> FindOverhangs(const Object& object, const Matrix4& world,
                                                     double ground_mm, SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_OVERHANG_H_
