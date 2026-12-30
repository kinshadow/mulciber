#ifndef MULCIBER_CORE_DOCUMENT_CARRIED_SURFACE_H_
#define MULCIBER_CORE_DOCUMENT_CARRIED_SURFACE_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>

#include "core/document/document.h"
#include "core/geometry/solids.h"

namespace mulciber {

// How colors and painting stay on a surface when a mesh is made from others.

// One of the meshes that a new one was made from, and what its triangles bring along.
struct SurfaceSource {
  // Its color, colors of single triangles, and painting. Null if they bring nothing.
  const Part* part = nullptr;
  Matrix4 transform;  // From that part to the new mesh.
  // Without a part: the filament that they are painted with.
  std::optional<std::size_t> filament = {};
  // Whether painting for supports, seams and fuzzy skin comes along too.
  bool has_attributes = false;
};

// Sets the colors and the painting of `result`, which already has its new mesh, filament and color.
// `origins` has one entry for each triangle, with a number of `sources`. Lines between colors move
// by less than `finest`. Triangles in `keeps_corners` may have moved, but have the same corners in
// the same order as their origin, and so exactly the same painting. It is empty, or has an entry
// for each triangle. Stops early if `is_canceled` returns true, and `result` is useless then.
void CarrySurface(Part& result, std::span<const SolidTriangle> origins,
                  std::span<const SurfaceSource> sources, double finest,
                  const std::function<bool()>& is_canceled = {},
                  std::span<const std::uint8_t> keeps_corners = {});

// The size of the smallest pieces that painting is divided into, for something that is drawn with
// this transform.
[[nodiscard]] double FinestPaint(const Matrix4& to_world);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_CARRIED_SURFACE_H_
