#ifndef MULCIBER_CORE_DOCUMENT_FIT_H_
#define MULCIBER_CORE_DOCUMENT_FIT_H_

#include <optional>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/nearest.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Two objects that overlap, or are nearer to each other than they should be (DT15).
struct FitPair {
  enum class Kind { kOverlap, kTouching, kNear };

  InstanceId first;
  InstanceId second;
  Kind kind = Kind::kNear;
  // Between the surfaces. 0 if they touch.
  double distance_mm = 0;
  // Of what both cover.
  double overlap_mm3 = 0;
  // False if one of them isn't closed. Then it can't be known whether they overlap.
  bool is_solid = true;
  // In the world: the surface of what both cover, or the areas that are too near.
  std::vector<Facet> surface = {};
};

struct FitOptions {
  double gap_mm = 0.2;  // What is no farther away than this is too near.
  // If it isn't empty, only pairs with one of these are checked.
  Selection selection = {};
  Selection left_out = {};
};

// Sorted: overlaps first, and then the nearest first. Nothing if it was canceled. May take long,
// and can run in any thread.
[[nodiscard]] std::optional<std::vector<FitPair>> CheckFit(const Scene& scene,
                                                           const FitOptions& options,
                                                           SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_FIT_H_
