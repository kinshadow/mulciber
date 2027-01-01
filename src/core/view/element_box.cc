#include "core/view/element_box.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/view/depth_picture.h"
#include "core/view/view_outline.h"

namespace mulciber {
namespace {

constexpr PictureSize kPictureSize = {.width = 768, .height = 768};

// What counts as completely inside, once the corners are. Without an outline, that is enough.
struct Area {
  const ViewOutline* outline = nullptr;

  bool HasEdge(const SeenVertex& from, const SeenVertex& to) const {
    return from.is_inside && to.is_inside &&
           (outline == nullptr || !outline->Crosses({from.x, from.y}, {to.x, to.y}));
  }
  bool HasTriangle(const std::array<SeenVertex, 3>& corners) const {
    const auto& [a, b, c] = corners;
    return HasEdge(a, b) && HasEdge(b, c) && HasEdge(c, a);
  }
};

ElementSet Find(const MeshElements& elements, ElementKind kind,
                const std::vector<SeenVertex>& vertices, const Area& area, bool is_mirrored,
                bool is_through) {
  const auto corners_of = [&](std::uint32_t triangle) {
    const auto [a, b, c] = elements.triangles()[triangle];
    return std::array<SeenVertex, 3>{vertices[a], vertices[b], vertices[c]};
  };
  const auto triangle_count = static_cast<std::uint32_t>(elements.triangles().size());
  ElementSet result = elements.None(kind);

  if (kind == ElementKind::kShell) {
    // All of it must be inside, and some of it seen.
    ElementSet whole = elements.Inverted(result);
    for (std::uint32_t i = 0; i < triangle_count; ++i) {
      if (whole.Contains(elements.ShellOf(i)) && !area.HasTriangle(corners_of(i))) {
        whole.Set(elements.ShellOf(i), false);
      }
    }
    if (whole.empty()) {
      return result;
    }
    const ElementSet seen =
        Find(elements, ElementKind::kTriangle, vertices, area, is_mirrored, is_through);
    for (std::uint32_t i = 0; i < triangle_count; ++i) {
      if (seen.Contains(i) && whole.Contains(elements.ShellOf(i))) {
        result.Set(elements.ShellOf(i), true);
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
          result.Set(i, area.HasEdge(vertices[a], vertices[b]));
        }
        break;
      default:
        for (std::uint32_t i = 0; i < triangle_count; ++i) {
          result.Set(i, area.HasTriangle(corners_of(i)));
        }
    }
    return result;
  }

  DepthPicture picture(kPictureSize);
  for (std::uint32_t i = 0; i < triangle_count; ++i) {
    picture.Draw(corners_of(i), i);
  }
  for (std::uint32_t i = 0; i < triangle_count; ++i) {
    const auto corners = corners_of(i);
    const auto& [a, b, c] = corners;
    const bool is_facing_away = IsFacingAway(corners, is_mirrored);
    if (kind == ElementKind::kTriangle) {
      result.Set(i, area.HasTriangle(corners) &&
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
        result.Set(element, area.HasEdge(from, to) &&
                                picture.Shows((from.x + to.x) / 2, (from.y + to.y) / 2,
                                              (from.depth + to.depth) / 2, is_facing_away));
      }
    }
  }
  return result;
}

}  // namespace

ElementSet ElementsInside(const MeshElements& elements, ElementKind kind, const Matrix4& world,
                          const Camera& camera, double aspect_ratio, const ViewBox& box,
                          bool is_through, const std::optional<Cut>& cut) {
  return Find(elements, kind,
              SeeVertices(elements, world, camera, aspect_ratio, box, kPictureSize, cut), {},
              IsMirrored(world), is_through);
}

ElementSet ElementsWithin(const MeshElements& elements, ElementKind kind, const Matrix4& world,
                          const Camera& camera, double aspect_ratio,
                          std::span<const ViewSpot> outline, bool is_through,
                          const std::optional<Cut>& cut) {
  const ViewOutline line(outline);
  if (!line.has_area()) {
    return elements.None(kind);
  }
  const ViewBox box = {
      .left = line.low().x, .top = line.low().y, .right = line.high().x, .bottom = line.high().y};
  // The same line in the picture.
  std::vector<ViewSpot> spots(outline.begin(), outline.end());
  for (ViewSpot& spot : spots) {
    spot = {.x = (spot.x - box.left) / (box.right - box.left) * kPictureSize.width,
            .y = (spot.y - box.top) / (box.bottom - box.top) * kPictureSize.height};
  }
  const ViewOutline in_picture(spots);
  std::vector<SeenVertex> vertices =
      SeeVertices(elements, world, camera, aspect_ratio, box, kPictureSize, cut);
  for (SeenVertex& vertex : vertices) {
    vertex.is_inside = vertex.is_inside && in_picture.Contains({vertex.x, vertex.y});
  }
  return Find(elements, kind, vertices, {.outline = &in_picture}, IsMirrored(world), is_through);
}

}  // namespace mulciber
