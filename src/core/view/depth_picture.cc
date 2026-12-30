#include "core/view/depth_picture.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mulciber {
namespace {

constexpr float kNothing = std::numeric_limits<float>::infinity();

}  // namespace

std::vector<SeenVertex> SeeVertices(const MeshElements& elements, const Matrix4& world,
                                    const Camera& camera, double aspect_ratio, const ViewBox& box,
                                    const PictureSize& size, const std::optional<Cut>& cut) {
  const double box_width = std::max(box.right - box.left, 1e-9);
  const double box_height = std::max(box.bottom - box.top, 1e-9);
  const bool is_perspective = camera.projection == Projection::kPerspective;
  const Matrix4 to_camera = camera.ViewMatrix() * world;
  std::vector<SeenVertex> vertices(elements.CountOf(ElementKind::kVertex));
  for (std::uint32_t i = 0; i < vertices.size(); ++i) {
    const Vec3d place = ToDouble(elements.Position(i));
    if (cut && cut->HeightOf(world.TransformPoint(place)) > 0) {
      continue;
    }
    const Vec3d in_view = to_camera.TransformPoint(place);
    const auto seen = camera.Seen(in_view, aspect_ratio);
    if (!seen) {
      continue;
    }
    const double x = (seen->x - box.left) / box_width;
    const double y = (seen->y - box.top) / box_height;
    const double away = -in_view.z;
    vertices[i] = {.x = static_cast<float>(x * size.width),
                   .y = static_cast<float>(y * size.height),
                   .depth = static_cast<float>(is_perspective ? -1 / away : away),
                   .is_in_front = true,
                   .is_inside = x >= 0 && x <= 1 && y >= 0 && y <= 1};
  }
  return vertices;
}

bool IsMirrored(const Matrix4& world) {
  return Dot(Cross(world.TransformVector({1, 0, 0}), world.TransformVector({0, 1, 0})),
             world.TransformVector({0, 0, 1})) < 0;
}

bool IsFacingAway(const std::array<SeenVertex, 3>& corners, bool is_mirrored) {
  const auto& [a, b, c] = corners;
  // As y goes down in the view, what goes around counterclockwise has a negative area.
  const float area = ((b.x - a.x) * (c.y - a.y)) - ((c.x - a.x) * (b.y - a.y));
  return is_mirrored ? area <= 0 : area >= 0;
}

DepthPicture::DepthPicture(const PictureSize& size)
    : size_(size),
      depths_(static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height),
              kNothing),
      triangles_(depths_.size(), kNone) {}

void DepthPicture::Draw(const std::array<SeenVertex, 3>& corners, std::uint32_t triangle) {
  if (!std::ranges::all_of(corners, &SeenVertex::is_in_front)) {
    return;
  }
  const auto [a, b, c] = corners;
  const float area = ((b.x - a.x) * (c.y - a.y)) - ((c.x - a.x) * (b.y - a.y));
  if (!(std::abs(area) > 0)) {
    return;
  }
  const auto [low_x, high_x] = std::minmax({a.x, b.x, c.x});
  const auto [low_y, high_y] = std::minmax({a.y, b.y, c.y});
  // Compared before converting, since far corners can be anywhere.
  if (high_x < 0 || high_y < 0 || low_x > static_cast<float>(size_.width) ||
      low_y > static_cast<float>(size_.height)) {
    return;
  }
  const auto pixel = [](float place, int count) {
    return static_cast<int>(std::clamp(place, 0.0F, static_cast<float>(count - 1)));
  };
  for (int y = pixel(low_y, size_.height); y <= pixel(high_y, size_.height); ++y) {
    for (int x = pixel(low_x, size_.width); x <= pixel(high_x, size_.width); ++x) {
      const float from_x = static_cast<float>(x) + 0.5F - a.x;
      const float from_y = static_cast<float>(y) + 0.5F - a.y;
      const float v = ((from_x * (c.y - a.y)) - ((c.x - a.x) * from_y)) / area;
      const float w = (((b.x - a.x) * from_y) - (from_x * (b.y - a.y))) / area;
      if (v >= 0 && w >= 0 && v + w <= 1) {
        const float depth = a.depth + (v * (b.depth - a.depth)) + (w * (c.depth - a.depth));
        const std::size_t index = Index(x, y);
        if (depth < depths_[index]) {
          depths_[index] = depth;
          triangles_[index] = triangle;
        }
      }
    }
  }
}

bool DepthPicture::Shows(float x, float y, float depth, bool is_facing_away) const {
  const int middle_x = std::clamp(static_cast<int>(x), 0, size_.width - 1);
  const int middle_y = std::clamp(static_cast<int>(y), 0, size_.height - 1);
  float farthest = -kNothing;
  for (int i = std::max(middle_y - 1, 0); i <= std::min(middle_y + 1, size_.height - 1); ++i) {
    for (int j = std::max(middle_x - 1, 0); j <= std::min(middle_x + 1, size_.width - 1); ++j) {
      const float here = depths_[Index(j, i)];
      if (!is_facing_away || here < kNothing) {
        farthest = std::max(farthest, here);
      }
    }
  }
  constexpr float kRounding = 1e-4F;
  return farthest == -kNothing || depth <= farthest + (kRounding * std::abs(farthest));
}

}  // namespace mulciber
