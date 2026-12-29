#ifndef MULCIBER_CORE_VIEW_COLORED_SURFACE_H_
#define MULCIBER_CORE_VIEW_COLORED_SURFACE_H_

#include <array>
#include <span>
#include <vector>

#include "core/document/surface_colors.h"
#include "core/geometry/mesh.h"
#include "core/view/smooth_normals.h"

namespace mulciber {

struct ColoredVertex {
  Vec3f position;
  Color color;
  PackedNormal normal = {};

  friend bool operator==(const ColoredVertex&, const ColoredVertex&) = default;
};

// For drawing. Where painting divides a triangle, there are several.
struct ColoredSurface {
  std::vector<ColoredVertex> vertices;
  std::vector<Triangle> triangles;
};

// `base` is the color of whatever has none of its own. Painting that can't be read, or that names a
// filament that doesn't exist, gets it too. Without `normals`, every triangle looks flat.
[[nodiscard]] ColoredSurface MakeColoredSurface(const Mesh& mesh, const SurfaceColors& colors,
                                                std::span<const Color> filaments, const Color& base,
                                                const SmoothNormals* normals = nullptr);

// The same for formats that can't divide a triangle: a color for each corner of each triangle.
struct CornerColors {
  std::vector<std::array<Color, 3>> triangles;
  bool is_approximate =
      false;  // Painting divides a triangle. It gets the color of the largest area.
};
[[nodiscard]] CornerColors MakeCornerColors(const Mesh& mesh, const SurfaceColors& colors,
                                            std::span<const Color> filaments, const Color& base);

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_COLORED_SURFACE_H_
