#include "core/geometry/near_surface.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <utility>

#include "core/geometry/box_tree.h"

namespace mulciber {
namespace {

Box BoxOf(const Facet& facet, double margin) {
  Box box;
  const Vec3d around{margin, margin, margin};
  for (const Vec3d& corner : facet) {
    box.Add(ToFloat(corner - around));
    box.Add(ToFloat(corner + around));
  }
  return box;
}

double DistanceOf(const Vec3d& point, const Facet& facet) {
  return NearestOf(Facet{point, point, point}, facet).Distance();
}

double LongestSide(const Facet& facet) {
  return std::max(
      {Length(facet[1] - facet[0]), Length(facet[2] - facet[1]), Length(facet[0] - facet[2])});
}

}  // namespace

std::optional<NearSurface> FindNearSurface(std::span<const Facet> surface,
                                           std::span<const Facet> other,
                                           const NearSurfaceOptions& options) {
  constexpr std::size_t kStepsBetweenQuestions = 256;
  NearSurface result;
  std::vector<Box> boxes;
  boxes.reserve(other.size());
  std::ranges::transform(other, std::back_inserter(boxes),
                         [](const Facet& facet) { return BoxOf(facet, 0); });
  const BoxTree tree(boxes);

  struct Piece {
    Facet facet;
    std::vector<std::uint32_t> candidates;  // What of `other` may be near enough.
  };
  std::size_t step = 0;
  std::vector<Piece> waiting;
  for (const Facet& whole : surface) {
    Piece first{whole, {}};
    tree.ForEachMeeting(BoxOf(whole, options.distance_mm),
                        [&first](std::uint32_t number) { first.candidates.push_back(number); });
    waiting.push_back(std::move(first));
    while (!waiting.empty()) {
      if (step++ % kStepsBetweenQuestions == 0 && options.should_stop && options.should_stop()) {
        return std::nullopt;
      }
      const Piece piece = std::move(waiting.back());
      waiting.pop_back();
      std::vector<std::uint32_t> candidates;
      bool is_inside = false;
      for (const std::uint32_t number : piece.candidates) {
        const Facet& facet = other[number];
        if (NearestOf(piece.facet, facet).Distance() > options.distance_mm) {
          continue;
        }
        candidates.push_back(number);
        // A facet has no dents, so what is between three near corners is near as well.
        is_inside = std::ranges::all_of(piece.facet, [&](const Vec3d& corner) {
          return DistanceOf(corner, facet) <= options.distance_mm;
        });
        if (is_inside) {
          break;
        }
      }
      if (candidates.empty()) {
        continue;
      }
      if (is_inside || LongestSide(piece.facet) <= options.border_mm) {
        if (result.facets.size() >= options.most_facets) {
          result.has_more = true;
          return result;
        }
        result.facets.push_back(piece.facet);
        continue;
      }
      // Into two, through the longest side.
      std::size_t from = 0;
      for (std::size_t i = 1; i < 3; ++i) {
        const auto length = [&piece](std::size_t side) {
          return Length(piece.facet.at((side + 1) % 3) - piece.facet.at(side));
        };
        if (length(i) > length(from)) {
          from = i;
        }
      }
      const Vec3d& a = piece.facet.at(from);
      const Vec3d& b = piece.facet.at((from + 1) % 3);
      const Vec3d& c = piece.facet.at((from + 2) % 3);
      const Vec3d middle = (a + b) * 0.5;
      waiting.push_back({{a, middle, c}, candidates});
      waiting.push_back({{middle, b, c}, std::move(candidates)});
    }
  }
  return result;
}

}  // namespace mulciber
