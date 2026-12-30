#ifndef MULCIBER_CORE_VIEW_DEPTH_PICTURE_H_
#define MULCIBER_CORE_VIEW_DEPTH_PICTURE_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/geometry/mesh_elements.h"
#include "core/geometry/vector.h"
#include "core/view/camera.h"
#include "core/view/pick.h"
#include "core/view/tilted_plane.h"

namespace mulciber {

// For finding which parts of a mesh are seen, without the graphics card.

struct PictureSize {
  int width = 1;
  int height = 1;
};

// A vertex as it is seen. `x` and `y` go from 0 to the size of the picture inside the box.
struct SeenVertex {
  float x = 0;
  float y = 0;
  // Changes evenly along straight lines in the view, and is smaller for what is nearer.
  float depth = 0;
  bool is_in_front = false;  // Of the camera, and not cut away.
  bool is_inside = false;    // The box.
};

// All vertices, seen through a part of the view. `world` goes from the mesh to the world.
[[nodiscard]] std::vector<SeenVertex> SeeVertices(const MeshElements& elements,
                                                  const Matrix4& world, const Camera& camera,
                                                  double aspect_ratio, const ViewBox& box,
                                                  const PictureSize& size,
                                                  const std::optional<Cut>& cut);

[[nodiscard]] bool IsMirrored(const Matrix4& world);
// The back of a surface is mostly behind its front.
[[nodiscard]] bool IsFacingAway(const std::array<SeenVertex, 3>& corners, bool is_mirrored);

// How far away everything is, and which triangle is seen there.
class DepthPicture {
 public:
  static constexpr auto kNone = static_cast<std::uint32_t>(-1);

  explicit DepthPicture(const PictureSize& size);

  // Does nothing if a corner isn't in front.
  void Draw(const std::array<SeenVertex, 3>& corners, std::uint32_t triangle);
  // False if something is in front of a point that is inside.
  bool Shows(float x, float y, float depth, bool is_facing_away) const;
  // kNone if there is nothing.
  std::uint32_t TriangleAt(int x, int y) const { return triangles_[Index(x, y)]; }
  const PictureSize& size() const { return size_; }

 private:
  std::size_t Index(int x, int y) const {
    return (static_cast<std::size_t>(y) * static_cast<std::size_t>(size_.width)) +
           static_cast<std::size_t>(x);
  }

  PictureSize size_;
  std::vector<float> depths_;
  std::vector<std::uint32_t> triangles_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_DEPTH_PICTURE_H_
