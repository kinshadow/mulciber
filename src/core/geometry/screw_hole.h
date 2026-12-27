#ifndef MULCIBER_CORE_GEOMETRY_SCREW_HOLE_H_
#define MULCIBER_CORE_GEOMETRY_SCREW_HOLE_H_

#include <span>
#include <string_view>

#include "core/geometry/mesh.h"

namespace mulciber {

// The numbers are used in the user interface.
enum class ScrewHoleKind {
  kPlain,
  kCountersunk,   // The top of a flat head is level with the face.
  kCounterbored,  // For a head like a cylinder.
  kInsert,        // For a threaded insert that is pressed in with heat.
  kNut,           // With six sides.
};
inline constexpr int kScrewHoleKindCount = 5;

// All in millimeters.
struct ScrewSize {
  std::string_view name;  // Such as "M3".
  double nominal = 0;
  double clearance = 0;   // The hole that it goes through freely, as in ISO 273 and ASME B18.2.8.
  double head_width = 0;  // Of a socket head, which is as high as the screw is thick.
  // Of a flat head whose edge is sharp. The widest of the usual ones.
  double flat_head_width = 0;
  double cone_degrees = 0;  // Of the flat head.
  double nut_width = 0;     // Between two flat sides.
  double nut_height = 0;
  // Differ from one maker to another. 0 if there is no usual one.
  double insert_hole_width = 0;
  double insert_length = 0;
};
// First the metric ones, from small to large.
[[nodiscard]] std::span<const ScrewSize> ScrewSizes();

// In millimeters. What `kind` doesn't need is ignored.
struct ScrewHole {
  ScrewHoleKind kind = ScrewHoleKind::kPlain;
  double width = 3.4;
  double head_width = 5.9;  // For a nut, between two flat sides.
  double head_depth = 3;    // Not for a flat head, where the cone says it.
  double cone_degrees = 90;
  double allowance = 0.2;  // Added to all widths, since printed holes come out narrow.
  double depth = 10;       // From the face to the end, with the head.

  friend bool operator==(const ScrewHole&, const ScrewHole&) = default;
};

[[nodiscard]] bool HasHead(ScrewHoleKind kind);
// The usual one for a screw. The depth is that of the insert, or 10 mm.
[[nodiscard]] ScrewHole UsualHole(ScrewHoleKind kind, const ScrewSize& size);
// The nearest one that gives a solid. All numbers must be finite.
[[nodiscard]] ScrewHole Corrected(ScrewHole hole);
// How deep the head goes, with the allowance. 0 if there is none.
[[nodiscard]] double HeadDepth(const ScrewHole& hole);

// How far the solid stands out of the face, so that nothing thin stays there.
inline constexpr double kAboveFaceMm = 0.5;
// The solid that is taken away. The face is at z = 0, and the hole goes down around the z axis.
// Circles are around the wanted ones, so that a round screw of that width goes in. Two corners of a
// nut are on the y axis.
[[nodiscard]] MeshPtr MakeScrewHole(const ScrewHole& hole);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SCREW_HOLE_H_
