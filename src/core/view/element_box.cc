#include "core/view/element_box.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace mulciber {
namespace {

constexpr int kPictureSize = 768;  // In both directions.
constexpr float kNothing = std::numeric_limits<float>::infinity();

// A vertex as it is seen. `x` and `y` go from 0 to kPictureSize inside the box.
struct SeenVertex {
  float x = 0;
  float y = 0;
  // Changes evenly along straight lines in the view, and is smaller for what is nearer.
  float depth = 0;
  bool is_in_front = false;  // Of the camera, and not cut away.
  bool is_inside = false;    // The box.
};

// How far away everything is, seen through the box.
class DepthPicture {
 public:
  DepthPicture() : depths_(static_cast<std::size_t>(kPictureSize) * kPictureSize, kNothing) {}

  void Draw(const std::array<SeenVertex, 3>& corners) {
    const auto [a, b, c] = corners;
    const float area = ((b.x - a.x) * (c.y - a.y)) - ((c.x - a.x) * (b.y - a.y));
    if (!(std::abs(area) > 0)) {
      return;
    }
    const auto [low_x, high_x] = std::minmax({a.x, b.x, c.x});
    const auto [low_y, high_y] = std::minmax({a.y, b.y, c.y});
    // Compared before converting, since far corners can be anywhere.
    if (high_x < 0 || high_y < 0 || low_x > kPictureSize || low_y > kPictureSize) {
      return;
    }
    const auto pixel = [](float place) {
      return static_cast<int>(std::clamp(place, 0.0F, static_cast<float>(kPictureSize - 1)));
    };
    for (int y = pixel(low_y); y <= pixel(high_y); ++y) {
      for (int x = pixel(low_x); x <= pixel(high_x); ++x) {
        const float from_x = static_cast<float>(x) + 0.5F - a.x;
        const float from_y = static_cast<float>(y) + 0.5F - a.y;
        const float v = ((from_x * (c.y - a.y)) - ((c.x - a.x) * from_y)) / area;
        const float w = (((b.x - a.x) * from_y) - (from_x * (b.y - a.y))) / area;
        if (v >= 0 && w >= 0 && v + w <= 1) {
          float& depth = depths_[Index(x, y)];
          depth = std::min(depth, a.depth + (v * (b.depth - a.depth)) + (w * (c.depth - a.depth)));
        }
      }
    }
  }

  // False if something is in front of a point that is inside. `is_facing_away` is for the back of a
  // surface, which is mostly behind its front.
  bool Shows(float x, float y, float depth, bool is_facing_away) const {
    const int middle_x = std::clamp(static_cast<int>(x), 0, kPictureSize - 1);
    const int middle_y = std::clamp(static_cast<int>(y), 0, kPictureSize - 1);
    float farthest = -kNothing;
    for (int i = std::max(middle_y - 1, 0); i <= std::min(middle_y + 1, kPictureSize - 1); ++i) {
      for (int j = std::max(middle_x - 1, 0); j <= std::min(middle_x + 1, kPictureSize - 1); ++j) {
        const float here = depths_[Index(j, i)];
        if (!is_facing_away || here < kNothing) {
          farthest = std::max(farthest, here);
        }
      }
    }
    constexpr float kRounding = 1e-4F;
    return farthest == -kNothing || depth <= farthest + (kRounding * std::abs(farthest));
  }

 private:
  static std::size_t Index(int x, int y) {
    return (static_cast<std::size_t>(y) * kPictureSize) + static_cast<std::size_t>(x);
  }

  std::vector<float> depths_;
};

}  // namespace

ElementSet ElementsInside(const MeshElements& elements, ElementKind kind, const Matrix4& world,
                          const Camera& camera, double aspect_ratio, const ViewBox& box,
                          bool is_through, const std::optional<Cut>& cut) {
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
    vertices[i] = {.x = static_cast<float>(x * kPictureSize),
                   .y = static_cast<float>(y * kPictureSize),
                   .depth = static_cast<float>(is_perspective ? -1 / away : away),
                   .is_in_front = true,
                   .is_inside = x >= 0 && x <= 1 && y >= 0 && y <= 1};
  }
  const auto corners_of = [&](std::uint32_t triangle) {
    const auto [a, b, c] = elements.triangles()[triangle];
    return std::array<SeenVertex, 3>{vertices[a], vertices[b], vertices[c]};
  };
  const auto triangle_count = static_cast<std::uint32_t>(elements.triangles().size());
  ElementSet result = elements.None(kind);

  if (kind == ElementKind::kShell) {
    // All of it must be inside, and some of it seen.
    const ElementSet seen = ElementsInside(elements, ElementKind::kTriangle, world, camera,
                                           aspect_ratio, box, is_through, cut);
    for (std::uint32_t i = 0; i < triangle_count; ++i) {
      if (seen.Contains(i)) {
        result.Set(elements.ShellOf(i), true);
      }
    }
    for (std::uint32_t i = 0; i < triangle_count; ++i) {
      if (!std::ranges::all_of(corners_of(i), &SeenVertex::is_inside)) {
        result.Set(elements.ShellOf(i), false);
      }
    }
    return result;
  }

  if (is_through) {
    switch (kind) {
      case ElementKind::kVertex:
        for (std::uint32_t i = 0; i < vertices.size(); ++i) {
          result.Set(i, vertices[i].is_inside);
        }
        break;
      case ElementKind::kEdge:
        for (std::uint32_t i = 0; i < elements.edges().size(); ++i) {
          const auto [a, b] = elements.edges()[i];
          result.Set(i, vertices[a].is_inside && vertices[b].is_inside);
        }
        break;
      default:
        for (std::uint32_t i = 0; i < triangle_count; ++i) {
          result.Set(i, std::ranges::all_of(corners_of(i), &SeenVertex::is_inside));
        }
    }
    return result;
  }

  DepthPicture picture;
  for (std::uint32_t i = 0; i < triangle_count; ++i) {
    const auto corners = corners_of(i);
    if (std::ranges::all_of(corners, &SeenVertex::is_in_front)) {
      picture.Draw(corners);
    }
  }
  const bool is_mirrored =
      Dot(Cross(world.TransformVector({1, 0, 0}), world.TransformVector({0, 1, 0})),
          world.TransformVector({0, 0, 1})) < 0;
  for (std::uint32_t i = 0; i < triangle_count; ++i) {
    const auto corners = corners_of(i);
    const auto& [a, b, c] = corners;
    // As y goes down in the view, what goes around counterclockwise has a negative area.
    const float area = ((b.x - a.x) * (c.y - a.y)) - ((c.x - a.x) * (b.y - a.y));
    const bool is_facing_away = is_mirrored ? area <= 0 : area >= 0;
    if (kind == ElementKind::kTriangle) {
      result.Set(i, a.is_inside && b.is_inside && c.is_inside &&
                        picture.Shows((a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3,
                                      (a.depth + b.depth + c.depth) / 3, is_facing_away));
      continue;
    }
    // One of the triangles beside a vertex or an edge is enough.
    for (std::size_t k = 0; k < 3; ++k) {
      const SeenVertex& from = corners.at(k);
      const SeenVertex& to = corners.at((k + 1) % 3);
      const std::uint32_t element =
          kind == ElementKind::kVertex ? elements.triangles()[i].at(k) : elements.EdgesOf(i).at(k);
      if (element == MeshElements::kNone || result.Contains(element)) {
        continue;
      }
      if (kind == ElementKind::kVertex) {
        result.Set(element,
                   from.is_inside && picture.Shows(from.x, from.y, from.depth, is_facing_away));
      } else {
        result.Set(element, from.is_inside && to.is_inside &&
                                picture.Shows((from.x + to.x) / 2, (from.y + to.y) / 2,
                                              (from.depth + to.depth) / 2, is_facing_away));
      }
    }
  }
  return result;
}

}  // namespace mulciber
