#ifndef MULCIBER_CORE_GEOMETRY_SCREW_THREAD_H_
#define MULCIBER_CORE_GEOMETRY_SCREW_THREAD_H_

#include <cstddef>
#include <span>
#include <string_view>

#include "core/geometry/mesh.h"

namespace mulciber {

// In millimeters. The usual (coarse) ones of ISO 261 and ASME B1.1. Both have the same profile,
// with sides at 60 degrees.
struct ThreadSize {
  std::string_view name;  // Such as "M6" or "1/4-20".
  double width = 0;       // Of the screw, outside.
  double pitch = 0;       // From one turn to the next.
};
// First the metric ones, from small to large.
[[nodiscard]] std::span<const ThreadSize> ThreadSizes();

enum class ThreadKind {
  kHole,  // What is taken away for a screw to go in.
  kRod,
  kRing,  // What is taken away from around a pin to make it a screw.
};

// In millimeters. It turns around the z axis.
struct ScrewThread {
  ThreadKind kind = ThreadKind::kHole;
  double width = 6;  // Of the screw, outside, also for a hole.
  double pitch = 1;
  double allowance = 0.2;  // A hole is wider by this, and the others are narrower.
  bool is_left_handed = false;
  double bottom = -10;
  double top = 0;
  // A screw starts there, so the ends of the thread are beveled. What is taken away goes a little
  // farther, so that nothing thin stays.
  bool is_open_at_bottom = false;
  bool is_open_at_top = true;
  double ring_width = 0;  // For kRing, outside.

  friend bool operator==(const ScrewThread&, const ScrewThread&) = default;
};

// The nearest one that gives a solid. All numbers must be finite.
[[nodiscard]] ScrewThread Corrected(ScrewThread thread);
// At the bottom of its grooves, without the allowance. A hole for it must be this wide.
[[nodiscard]] double CoreWidth(double width, double pitch);
// The size whose screw has nearly this width, or whose hole does before the thread is cut.
[[nodiscard]] std::size_t NearestThreadSize(double width, bool is_hole);

// So that a model can't take all memory.
inline constexpr double kMostThreadTurns = 500;
// Null if it has more turns than that. Threads that are made alike fit into each other at the same
// height.
[[nodiscard]] MeshPtr MakeScrewThread(const ScrewThread& thread);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SCREW_THREAD_H_
