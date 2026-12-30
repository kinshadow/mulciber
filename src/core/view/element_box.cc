#include "core/view/element_box.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/view/depth_picture.h"

namespace mulciber {
namespace {

constexpr PictureSize kPictureSize = {.width = 768, .height = 768};

}  // namespace

ElementSet ElementsInside(const MeshElements& elements, ElementKind kind, const Matrix4& world,
                          const Camera& camera, double aspect_ratio, const ViewBox& box,
                          bool is_through, const std::optional<Cut>& cut) {
  const std::vector<SeenVertex> vertices =
      SeeVertices(elements, world, camera, aspect_ratio, box, kPictureSize, cut);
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

  DepthPicture picture(kPictureSize);
  for (std::uint32_t i = 0; i < triangle_count; ++i) {
    picture.Draw(corners_of(i), i);
  }
  const bool is_mirrored = IsMirrored(world);
  for (std::uint32_t i = 0; i < triangle_count; ++i) {
    const auto corners = corners_of(i);
    const auto& [a, b, c] = corners;
    const bool is_facing_away = IsFacingAway(corners, is_mirrored);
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
