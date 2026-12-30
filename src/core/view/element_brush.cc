#include "core/view/element_brush.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace mulciber {
namespace {

struct Place {
  float x = 0;
  float y = 0;
};

float Turn(const Place& a, const Place& b, const Place& c) {
  return ((b.x - a.x) * (c.y - a.y)) - ((c.x - a.x) * (b.y - a.y));
}

float SquaredDistance(const Place& p, const Place& a, const Place& b) {
  const float x = b.x - a.x;
  const float y = b.y - a.y;
  const float squared = (x * x) + (y * y);
  const float along =
      squared > 0 ? std::clamp((((p.x - a.x) * x) + ((p.y - a.y) * y)) / squared, 0.0F, 1.0F) : 0;
  const float dx = p.x - a.x - (along * x);
  const float dy = p.y - a.y - (along * y);
  return (dx * dx) + (dy * dy);
}

}  // namespace

// A line with a round brush along it, in pixels of the picture.
struct ElementBrush::Way {
  Place from;
  Place to;
  float squared_radius = 0;
  Place low;  // Around all of it.
  Place high;

  Way(const Place& start, const Place& end, float radius)
      : from(start),
        to(end),
        squared_radius(radius * radius),
        low{std::min(start.x, end.x) - radius, std::min(start.y, end.y) - radius},
        high{std::max(start.x, end.x) + radius, std::max(start.y, end.y) + radius} {}

  bool Touches(float x, float y) const {
    return x >= low.x && x <= high.x && y >= low.y && y <= high.y &&
           SquaredDistance({x, y}, from, to) <= squared_radius;
  }

  bool Touches(const Place& a, const Place& b) const {
    if (std::max(a.x, b.x) < low.x || std::min(a.x, b.x) > high.x || std::max(a.y, b.y) < low.y ||
        std::min(a.y, b.y) > high.y) {
      return false;
    }
    const bool is_crossing =
        Turn(a, b, from) * Turn(a, b, to) < 0 && Turn(from, to, a) * Turn(from, to, b) < 0;
    return is_crossing || SquaredDistance(a, from, to) <= squared_radius ||
           SquaredDistance(b, from, to) <= squared_radius ||
           SquaredDistance(from, a, b) <= squared_radius ||
           SquaredDistance(to, a, b) <= squared_radius;
  }

  bool Touches(const std::array<SeenVertex, 3>& corners) const {
    const Place a{corners[0].x, corners[0].y};
    const Place b{corners[1].x, corners[1].y};
    const Place c{corners[2].x, corners[2].y};
    if (Touches(a, b) || Touches(b, c) || Touches(c, a)) {
      return true;
    }
    const float ab = Turn(a, b, from);
    const float bc = Turn(b, c, from);
    const float ca = Turn(c, a, from);
    return (ab > 0 && bc > 0 && ca > 0) || (ab < 0 && bc < 0 && ca < 0);
  }
};

ElementBrush::ElementBrush(std::shared_ptr<const MeshElements> elements, ElementKind kind,
                           const Matrix4& world, const Camera& camera, const ViewSize& size,
                           bool is_through, const std::optional<Cut>& cut)
    : elements_(std::move(elements)), kind_(kind), is_through_(is_through) {
  constexpr double kMostPixels = 1024;  // Along the longer side.
  pixels_per_point_ = std::min(1.0, kMostPixels / std::max({size.width, size.height, 1.0}));
  const PictureSize pixels = {
      .width = std::max(static_cast<int>(std::ceil(size.width * pixels_per_point_)), 1),
      .height = std::max(static_cast<int>(std::ceil(size.height * pixels_per_point_)), 1)};
  // Rounding up mustn't stretch it.
  const ViewBox box = {.left = 0,
                       .top = 0,
                       .right = pixels.width / (std::max(size.width, 1.0) * pixels_per_point_),
                       .bottom = pixels.height / (std::max(size.height, 1.0) * pixels_per_point_)};
  vertices_ = SeeVertices(*elements_, world, camera, size.aspect_ratio(), box, pixels, cut);
  if (!is_through_) {
    picture_.emplace(pixels);
    for (std::uint32_t i = 0; i < elements_->triangles().size(); ++i) {
      picture_->Draw(CornersOf(i), i);
    }
  }
  FindSpots(IsMirrored(world));
}

std::array<SeenVertex, 3> ElementBrush::CornersOf(std::uint32_t triangle) const {
  const auto [a, b, c] = elements_->triangles()[triangle];
  return {vertices_[a], vertices_[b], vertices_[c]};
}

void ElementBrush::FindSpots(bool is_mirrored) {
  const bool has_edges = kind_ == ElementKind::kEdge;
  const bool has_vertices = kind_ == ElementKind::kVertex;
  std::vector<std::uint8_t> is_found(
      has_edges || has_vertices ? elements_->CountOf(kind_) : std::size_t{0}, 0);
  for (std::uint32_t i = 0; i < elements_->triangles().size(); ++i) {
    const std::array<SeenVertex, 3> corners = CornersOf(i);
    const bool is_facing_away = IsFacingAway(corners, is_mirrored);
    const auto shows = [&](float x, float y, float depth) {
      const bool is_in_view = x >= 0 && y >= 0 &&
                              (!picture_ || (x <= static_cast<float>(picture_->size().width) &&
                                             y <= static_cast<float>(picture_->size().height)));
      return !picture_ || (is_in_view && picture_->Shows(x, y, depth, is_facing_away));
    };
    if (!has_edges && !has_vertices) {
      const auto& [a, b, c] = corners;
      const Spot middle{(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, i};
      if (picture_ && a.is_in_front && b.is_in_front && c.is_in_front &&
          shows(middle.x, middle.y, (a.depth + b.depth + c.depth) / 3)) {
        spots_.push_back(middle);
      }
      continue;
    }
    for (std::size_t k = 0; k < 3; ++k) {
      const SeenVertex& from = corners.at(k);
      const SeenVertex& to = corners.at((k + 1) % 3);
      const std::uint32_t element =
          has_vertices ? elements_->triangles()[i].at(k) : elements_->EdgesOf(i).at(k);
      if (element == MeshElements::kNone || is_found[element] != 0 || !from.is_in_front) {
        continue;
      }
      if (has_vertices && shows(from.x, from.y, from.depth)) {
        is_found[element] = 1;
        spots_.push_back({from.x, from.y, element});
      } else if (has_edges && to.is_in_front) {
        // A part of it is enough.
        const bool is_seen = std::ranges::any_of(std::array{0.5F, 0.15F, 0.85F}, [&](float part) {
          return shows(from.x + (part * (to.x - from.x)), from.y + (part * (to.y - from.y)),
                       from.depth + (part * (to.depth - from.depth)));
        });
        if (is_seen) {
          is_found[element] = 1;
          edges_.push_back(element);
        }
      }
    }
  }
}

void ElementBrush::AddPixels(const DepthPicture& picture, const Way& way,
                             std::vector<std::uint32_t>& result) {
  const PictureSize& size = picture.size();
  const auto pixel = [](float place, int count) {
    return static_cast<int>(std::clamp(place, 0.0F, static_cast<float>(count - 1)));
  };
  std::uint32_t last = DepthPicture::kNone;
  const auto add = [&](int x, int y) {
    const std::uint32_t triangle = picture.TriangleAt(x, y);
    if (triangle != last && triangle != DepthPicture::kNone) {
      result.push_back(triangle);
    }
    last = triangle;
  };
  for (int y = pixel(way.low.y, size.height); y <= pixel(way.high.y, size.height); ++y) {
    for (int x = pixel(way.low.x, size.width); x <= pixel(way.high.x, size.width); ++x) {
      if (way.Touches(static_cast<float>(x) + 0.5F, static_cast<float>(y) + 0.5F)) {
        add(x, y);
      }
    }
  }
}

std::vector<std::uint32_t> ElementBrush::Sweep(const ViewSpot& from, const ViewSpot& to,
                                               double radius) const {
  const auto place = [this](const ViewSpot& spot) {
    return Place{static_cast<float>(spot.x * pixels_per_point_),
                 static_cast<float>(spot.y * pixels_per_point_)};
  };
  // At least one pixel, or it could touch nothing.
  const Way way(place(from), place(to),
                static_cast<float>(std::max(radius * pixels_per_point_, 1.0)));
  std::vector<std::uint32_t> result;
  for (const Spot& spot : spots_) {
    if (way.Touches(spot.x, spot.y)) {
      result.push_back(spot.element);
    }
  }
  for (const std::uint32_t edge : edges_) {
    const auto [a, b] = elements_->edges()[edge];
    if (way.Touches(Place{vertices_[a].x, vertices_[a].y}, Place{vertices_[b].x, vertices_[b].y})) {
      result.push_back(edge);
    }
  }
  if (kind_ == ElementKind::kVertex || kind_ == ElementKind::kEdge) {
    return result;
  }
  if (picture_) {
    // The middles alone would miss large triangles, and the picture alone very small ones.
    AddPixels(*picture_, way, result);
  } else {
    for (std::uint32_t i = 0; i < elements_->triangles().size(); ++i) {
      const std::array<SeenVertex, 3> corners = CornersOf(i);
      if (std::ranges::all_of(corners, &SeenVertex::is_in_front) && way.Touches(corners)) {
        result.push_back(i);
      }
    }
  }
  if (kind_ == ElementKind::kShell) {
    std::ranges::transform(result, result.begin(),
                           [this](std::uint32_t triangle) { return elements_->ShellOf(triangle); });
    std::ranges::sort(result);
    const auto rest = std::ranges::unique(result);
    result.erase(rest.begin(), rest.end());
  }
  return result;
}

}  // namespace mulciber
