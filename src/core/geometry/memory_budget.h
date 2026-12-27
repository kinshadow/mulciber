#ifndef MULCIBER_CORE_GEOMETRY_MEMORY_BUDGET_H_
#define MULCIBER_CORE_GEOMETRY_MEMORY_BUDGET_H_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace mulciber {

// A budget refused a request.
class OverBudget : public std::bad_alloc {
 public:
  explicit OverBudget(std::uint64_t needed) : needed_bytes(needed) {}
  const char* what() const noexcept override { return "over the memory limit"; }

  std::uint64_t needed_bytes;  // In all, with what is in use already.
};

// Counts the memory that some work uses, and refuses what is over the limit. Can be used from
// several threads.
class MemoryBudget {
 public:
  static constexpr std::uint64_t kNoLimit = std::numeric_limits<std::uint64_t>::max();

  explicit MemoryBudget(std::uint64_t limit = kNoLimit) : limit_(limit) {}
  MemoryBudget(const MemoryBudget&) = delete;
  MemoryBudget& operator=(const MemoryBudget&) = delete;
  ~MemoryBudget() = default;

  // Throws OverBudget if it is too much.
  void Take(std::uint64_t bytes);
  void GiveBack(std::uint64_t bytes) noexcept { used_ -= bytes; }

  std::uint64_t limit() const { return limit_; }
  std::uint64_t used() const { return used_; }
  std::uint64_t peak() const { return peak_; }

  // For tests: refuses the request with this number, counted from 0.
  void RefuseRequest(std::uint64_t number) { refused_request_ = number; }

 private:
  std::uint64_t limit_;
  std::atomic<std::uint64_t> used_ = 0;
  std::atomic<std::uint64_t> peak_ = 0;
  std::atomic<std::uint64_t> requests_ = 0;
  std::atomic<std::uint64_t> refused_request_ = kNoLimit;
};

// For memory that something else allocates. Gives it back at the end.
class MemoryClaim {
 public:
  // Throws OverBudget if it is too much.
  MemoryClaim(MemoryBudget& budget, std::uint64_t bytes) : budget_(&budget), bytes_(bytes) {
    budget.Take(bytes);
  }
  MemoryClaim(MemoryClaim&& other) noexcept
      : budget_(other.budget_), bytes_(std::exchange(other.bytes_, 0)) {}
  MemoryClaim& operator=(MemoryClaim&& other) noexcept {
    std::swap(budget_, other.budget_);
    std::swap(bytes_, other.bytes_);
    return *this;
  }
  MemoryClaim(const MemoryClaim&) = delete;
  MemoryClaim& operator=(const MemoryClaim&) = delete;
  ~MemoryClaim() { budget_->GiveBack(bytes_); }

 private:
  MemoryBudget* budget_;
  std::uint64_t bytes_;
};

// Asks a budget first. Throws OverBudget if it refuses.
template <typename T>
class BudgetAllocator {
 public:
  // The names are given by the standard library.
  // NOLINTBEGIN(readability-identifier-naming)
  using value_type = T;
  using propagate_on_container_move_assignment = std::true_type;
  using propagate_on_container_swap = std::true_type;
  // NOLINTEND(readability-identifier-naming)

  // Implicit, so that a vector can be made from a budget.
  BudgetAllocator(MemoryBudget& budget) : budget_(&budget) {}  // NOLINT(*-explicit-*)
  template <typename U>
  BudgetAllocator(const BudgetAllocator<U>& other)  // NOLINT(*-explicit-*)
      : budget_(other.budget()) {}

  // NOLINTBEGIN(readability-identifier-naming)
  T* allocate(std::size_t count) {
    budget_->Take(count * sizeof(T));
    try {
      return std::allocator<T>().allocate(count);
    } catch (...) {
      budget_->GiveBack(count * sizeof(T));
      throw;
    }
  }
  void deallocate(T* memory, std::size_t count) noexcept {
    std::allocator<T>().deallocate(memory, count);
    budget_->GiveBack(count * sizeof(T));
  }
  // NOLINTEND(readability-identifier-naming)

  MemoryBudget* budget() const { return budget_; }
  template <typename U>
  friend bool operator==(const BudgetAllocator& a, const BudgetAllocator<U>& b) {
    return a.budget() == b.budget();
  }

 private:
  MemoryBudget* budget_;
};

template <typename T>
using BudgetVector = std::vector<T, BudgetAllocator<T>>;

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_MEMORY_BUDGET_H_
