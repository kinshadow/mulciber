#ifndef MULCIBER_CORE_DOCUMENT_COLORING_H_
#define MULCIBER_CORE_DOCUMENT_COLORING_H_

#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <variant>

#include "core/document/document.h"

namespace mulciber {

// Gives colors to objects, parts and faces (CO2). All copies of an object have the same colors.

struct NoColor {
  friend bool operator==(const NoColor&, const NoColor&) = default;
};
// NoColor takes away what was painted, and the color of a part unless that is a filament. A number
// is a filament of the scene, counted from 0. A scene with filaments should have nothing else.
using ColorChoice = std::variant<NoColor, std::size_t, Color>;

// Colors what is printed of these objects, and leaves modifiers alone. With `keeps_painting`,
// triangles that have a color of their own keep it, unless the choice is NoColor.
[[nodiscard]] Scene WithObjectsColored(const Scene& scene, const std::set<ObjectId>& objects,
                                       const ColorChoice& choice, bool keeps_painting);

// The same for one part, whatever its role is.
[[nodiscard]] Scene WithPartColored(const Scene& scene, ObjectId object, std::size_t part,
                                    const ColorChoice& choice, bool keeps_painting);

// Colors triangles of a part. They must be sorted, and each there only once.
[[nodiscard]] Scene WithTrianglesColored(const Scene& scene, ObjectId object, std::size_t part,
                                         std::span<const std::uint32_t> triangles,
                                         const ColorChoice& choice);

// What is seen at a place on a triangle of a copy, in the world. NoColor if nobody gave it one.
[[nodiscard]] ColorChoice ColorAt(const Scene& scene, const InstanceId& copy, std::size_t part,
                                  std::size_t triangle, const Vec3d& point);

// True if each triangle has a color of its own, so that the one of the part isn't seen.
[[nodiscard]] bool IsAllPainted(const Part& part);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_COLORING_H_
