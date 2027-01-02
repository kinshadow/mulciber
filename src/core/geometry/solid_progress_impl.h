#ifndef MULCIBER_CORE_GEOMETRY_SOLID_PROGRESS_IMPL_H_
#define MULCIBER_CORE_GEOMETRY_SOLID_PROGRESS_IMPL_H_

#include <manifold/manifold.h>

#include <atomic>
#include <cstddef>

#include "core/geometry/solids.h"

namespace mulciber {

// Only for the files that use the Manifold library.
struct SolidProgress::Impl {
  manifold::ExecutionContext context;
  std::atomic<std::size_t> step = 0;
  std::atomic<std::size_t> step_count = 1;
  std::atomic<bool> has_started = false;
  std::atomic<double> fraction = 0;  // Until then.
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SOLID_PROGRESS_IMPL_H_
