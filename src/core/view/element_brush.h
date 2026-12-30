#ifndef MULCIBER_CORE_VIEW_ELEMENT_BRUSH_H_
#define MULCIBER_CORE_VIEW_ELEMENT_BRUSH_H_

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "core/geometry/mesh_elements.h"
#include "core/geometry/vector.h"
#include "core/view/camera.h"
#include "core/view/depth_picture.h"
#include "core/view/handles.h"
#include "core/view/tilted_plane.h"

namespace mulciber {

// A place in the view, in points from the top left.
struct ViewSpot {
  double x = 0;
  double y = 0;
};

// Finds the elements that a round brush touches, for one view of a mesh. Making it looks at the
// whole mesh once, so that each movement afterwards is quick.
class ElementBrush {
 public:
  // As for ElementsInside(). `elements` must not be null.
  ElementBrush(std::shared_ptr<const MeshElements> elements, ElementKind kind, const Matrix4& world,
               const Camera& camera, const ViewSize& size, bool is_through,
               const std::optional<Cut>& cut = {});

  // What is touched on the straight way between two places. Vertices, and edges and triangles that
  // are partly under it. Can have the same number more than once.
  std::vector<std::uint32_t> Sweep(const ViewSpot& from, const ViewSpot& to, double radius) const;

 private:
  struct Spot {
    float x = 0;
    float y = 0;
    std::uint32_t element = 0;
  };
  struct Way;

  void FindSpots(bool is_mirrored);
  static void AddPixels(const DepthPicture& picture, const Way& way,
                        std::vector<std::uint32_t>& result);
  std::array<SeenVertex, 3> CornersOf(std::uint32_t triangle) const;

  std::shared_ptr<const MeshElements> elements_;
  ElementKind kind_;
  bool is_through_;
  double pixels_per_point_ = 1;
  std::vector<SeenVertex> vertices_;
  std::optional<DepthPicture> picture_;  // Only if what is hidden doesn't count.
  // Vertices, or the middles of triangles.
  std::vector<Spot> spots_;
  std::vector<std::uint32_t> edges_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_ELEMENT_BRUSH_H_
