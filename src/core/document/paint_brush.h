#ifndef MULCIBER_CORE_DOCUMENT_PAINT_BRUSH_H_
#define MULCIBER_CORE_DOCUMENT_PAINT_BRUSH_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>

#include "core/document/document.h"
#include "core/document/paint_tree.h"
#include "core/geometry/mesh_features.h"

namespace mulciber {

// One stroke of a brush that paints a part (CO4). The brush is a ball that moves along the surface.
// Triangles that are only partly in it are divided, so that the edge is round on large ones too.
class PaintStroke {
 public:
  struct Spot {
    std::uint32_t triangle = 0;
    Vec3d point;  // On that triangle, in the world.
  };

  // `features` are those of the mesh of the part, and `world` is where a copy of it is. `state` is
  // the number of a filament, counted from 1, or 0 to take painting away.
  PaintStroke(const Part& part, std::shared_ptr<const MeshFeatures> features, const Matrix4& world,
              double radius_mm, std::size_t state);

  // Paints what the ball touches on the straight way from the last spot, or only around this one if
  // it is the first or `is_apart`. Only surface that hangs together with a spot inside the ball, so
  // not the other side of a thin wall.
  void MoveTo(const Spot& spot, bool is_apart = false);

  // The colors of the part with what was painted so far. Null if it has none.
  [[nodiscard]] SurfaceColorsPtr Result() const;

 private:
  struct Ball {
    Vec3d from;
    Vec3d to;
    double square_radius = 0;
  };

  std::array<Vec3d, 3> CornersOf(std::uint32_t triangle) const;
  void Paint(std::uint32_t triangle, const Ball& ball);

  MeshPtr mesh_;
  SurfaceColorsPtr old_;
  std::shared_ptr<const MeshFeatures> features_;
  Matrix4 world_;
  double radius_;
  double finest_;
  std::size_t state_;
  std::optional<Spot> last_;
  std::map<std::uint32_t, PaintNode> changed_;  // By triangle.
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PAINT_BRUSH_H_
