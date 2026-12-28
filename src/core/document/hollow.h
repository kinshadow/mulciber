#ifndef MULCIBER_CORE_DOCUMENT_HOLLOW_H_
#define MULCIBER_CORE_DOCUMENT_HOLLOW_H_

#include <cstddef>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/cavity.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Hollowing an object to walls of one thickness, with holes that drain it (ME3).

// The space inside all parts of an object together. Holes of the object have walls too.
struct ObjectCavity {
  InstanceId copy;
  Cavity space;
  MeshPtr whole;  // All parts in one, before anything is taken out.
  Matrix4 world;  // Of both meshes.
};

// The wall is measured on this copy, in the world. May take long.
[[nodiscard]] std::variant<ObjectCavity, CavityError> FindCavity(const Scene& scene,
                                                                 const InstanceId& copy,
                                                                 double wall_mm,
                                                                 SolidProgress& progress);

// Goes from a place on the surface into the cavity.
struct DrainHole {
  Vec3d point;                 // In the world.
  Vec3d outward = {0, 0, -1};  // From the surface. Has length 1.
};

// Straight down from the lowest place of the cavity to the surface.
[[nodiscard]] DrainHole DrainAtBottom(const ObjectCavity& cavity);

// How far a hole that begins there must go. Nothing if it wouldn't meet the cavity, or only after
// more than `longest_mm`.
[[nodiscard]] std::optional<double> DrainDepth(const ObjectCavity& cavity, const DrainHole& hole,
                                               double longest_mm);

struct HollowRequest {
  std::vector<DrainHole> drains;  // Those that don't meet the cavity are left out.
  double drain_width_mm = 4;
  double longest_drain_mm = 20;
};

// The scene with the cavity taken out of the object, and so out of all of its copies. Its parts
// stay, with their colors and painting. May take long.
[[nodiscard]] std::variant<Scene, CavityError> WithCavity(const Scene& scene,
                                                          const ObjectCavity& cavity,
                                                          const HollowRequest& request,
                                                          SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_HOLLOW_H_
