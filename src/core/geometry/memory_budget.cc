#include "core/geometry/memory_budget.h"

namespace mulciber {

void MemoryBudget::Take(std::uint64_t bytes) {
  const bool is_refused = requests_++ == refused_request_;
  std::uint64_t used = used_;
  do {
    if (is_refused || used > limit_ || bytes > limit_ - used) {
      throw OverBudget(used > kNoLimit - bytes ? kNoLimit : used + bytes);
    }
  } while (!used_.compare_exchange_weak(used, used + bytes));
  std::uint64_t peak = peak_;
  while (peak < used + bytes && !peak_.compare_exchange_weak(peak, used + bytes)) {
  }
}

}  // namespace mulciber
