#ifndef MULCIBER_CORE_GEOMETRY_SHELLS_H_
#define MULCIBER_CORE_GEOMETRY_SHELLS_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/sides.h"

namespace mulciber {

// The pieces of a surface that are connected by edges with exactly two triangles.
struct Shells {
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

  struct Shell {
    std::size_t triangle_count = 0;
    std::uint32_t first_triangle = 0;
    Bounds bounds;
    double area_mm2 = 0;
    double turned_area_mm2 = 0;  // Of the triangles in is_turned.
    double volume_mm3 = 0;       // After turning those. Means little if it isn't closed.
    bool is_closed = true;
    bool is_even = true;  // No triangle has to be turned.
    // Has no two sides, like a strip that is turned over once before its ends are joined.
    bool is_one_sided = false;
    // The smallest closed one around it, or kNone. Only known for closed ones.
    std::uint32_t around = kNone;
  };

  explicit Shells(MemoryBudget& budget) : shells(budget), numbers(budget), is_turned(budget) {}

  BudgetVector<Shell> shells;
  BudgetVector<std::uint32_t> numbers;  // Of the shell, for each triangle.
  // For each triangle, 1 if it faces another way than the first triangle of its shell.
  BudgetVector<std::uint8_t> is_turned;
};

// `across` is from SideTable. `check` is called now and then, and may throw to end this.
[[nodiscard]] Shells FindShells(std::span<const Vec3f> vertices,
                                std::span<const Triangle> triangles, std::span<const Side> across,
                                MemoryBudget& budget, const std::function<void()>& check);

// True for a closed shell that encloses almost nothing for its area, such as a sheet that is folded
// flat. `whole_mm` is the size of all shells together.
[[nodiscard]] bool IsPaperThin(const Shells::Shell& shell, double whole_mm);

[[nodiscard]] std::uint64_t EstimateShellsBytes(std::size_t triangle_count);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SHELLS_H_
