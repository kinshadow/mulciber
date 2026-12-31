#include "core/mesh_ops/resolve_intersections/tidy_cuts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mulciber {
namespace {

class Tidier {
 public:
  Tidier(std::span<const Vec3f> old_vertices, double tolerance_mm, OuterSurface& surface)
      : old_vertices_(old_vertices), tolerance_(tolerance_mm), surface_(surface) {
    for (std::size_t i = 0; i < surface.triangles.size(); ++i) {
      if (surface.sources[i].is_changed) {
        for (const std::uint32_t corner : surface.triangles[i]) {
          around_[corner];
        }
      }
    }
    for (std::uint32_t i = 0; i < surface.triangles.size(); ++i) {
      for (const std::uint32_t corner : surface.triangles[i]) {
        if (const auto found = around_.find(corner); found != around_.end()) {
          found->second.push_back(i);
        }
      }
    }
  }

  void Run() {
    const auto count = static_cast<std::uint32_t>(surface_.new_vertices.size());
    const auto first = static_cast<std::uint32_t>(old_vertices_.size());
    for (std::uint32_t i = 0; i < count; ++i) {
      JoinWithNearest(first + i);
    }
    // Several can lie side by side, and have to wait for each other.
    constexpr int kPasses = 4;
    for (int pass = 0; pass < kPasses; ++pass) {
      for (std::uint32_t i = 0; i < surface_.triangles.size(); ++i) {
        if (surface_.sources[i].is_changed) {
          TurnLongEdge(i);
        }
      }
    }
    RemoveFlat();
    DivideCrowdedEdges();
  }

 private:
  const Vec3f& PlaceOf(std::uint32_t vertex) const {
    return vertex < old_vertices_.size() ? old_vertices_[vertex]
                                         : surface_.new_vertices[vertex - old_vertices_.size()];
  }

  std::set<std::uint32_t> NeighborsOf(std::uint32_t vertex) const {
    std::set<std::uint32_t> result;
    for (const std::uint32_t triangle : around_.at(vertex)) {
      result.insert(surface_.triangles[triangle].begin(), surface_.triangles[triangle].end());
    }
    result.erase(vertex);
    return result;
  }

  void JoinWithNearest(std::uint32_t vertex) {
    const auto found = around_.find(vertex);
    if (found == around_.end() || found->second.empty()) {
      return;
    }
    const std::set<std::uint32_t> neighbors = NeighborsOf(vertex);
    const Vec3d place = ToDouble(PlaceOf(vertex));
    std::uint32_t nearest = vertex;
    double distance = tolerance_;
    for (const std::uint32_t neighbor : neighbors) {
      if (const double own = Length(ToDouble(PlaceOf(neighbor)) - place); own < distance) {
        distance = own;
        nearest = neighbor;
      }
    }
    if (nearest == vertex || !around_.contains(nearest)) {
      return;
    }
    // Only the two triangles beside the edge may go. A third common neighbor would be pinched.
    const auto common = std::ranges::count_if(
        NeighborsOf(nearest), [&](std::uint32_t other) { return neighbors.contains(other); });
    const auto beside = std::ranges::count_if(found->second, [&](std::uint32_t triangle) {
      const Triangle& t = surface_.triangles[triangle];
      return std::ranges::find(t, nearest) != t.end();
    });
    if (common != 2 || beside != 2) {
      return;
    }
    const std::vector<std::uint32_t> triangles = std::move(found->second);
    found->second.clear();
    for (const std::uint32_t triangle : triangles) {
      Triangle& t = surface_.triangles[triangle];
      if (std::ranges::find(t, nearest) != t.end()) {
        for (const std::uint32_t corner : t) {
          if (const auto other = around_.find(corner); corner != vertex && other != around_.end()) {
            std::erase(other->second, triangle);
          }
        }
        t = {nearest, nearest, nearest};
        has_flat_ = true;
        continue;
      }
      std::ranges::replace(t, vertex, nearest);
      surface_.sources[triangle].is_changed = true;
      around_[nearest].push_back(triangle);
    }
  }

  // The place of the corner that is almost on the edge across from it, or 3.
  std::size_t CornerOnEdge(const Triangle& t) const {
    for (std::size_t i = 0; i < 3; ++i) {
      const Vec3d corner = ToDouble(PlaceOf(t[i]));
      const Vec3d start = ToDouble(PlaceOf(t[(i + 1) % 3]));
      const Vec3d along = ToDouble(PlaceOf(t[(i + 2) % 3])) - start;
      const double length = Length(along);
      const double place = Dot(corner - start, along);
      if (place > 0 && place < length * length &&
          Length(Cross(corner - start, along)) < tolerance_ * length) {
        return i;
      }
    }
    return 3;
  }

  // For a triangle with a corner on its opposite edge: gives that corner to the triangle beyond the
  // edge, which is divided there.
  void TurnLongEdge(std::uint32_t triangle) {
    const Triangle t = surface_.triangles[triangle];
    if (t[0] == t[1] || std::ranges::any_of(t, [this](std::uint32_t vertex) {
          return !around_.contains(vertex);
        })) {
      return;
    }
    const std::size_t on_edge = CornerOnEdge(t);
    if (on_edge == 3) {
      return;
    }
    const std::uint32_t corner = t.at(on_edge);
    const std::uint32_t a = t.at((on_edge + 1) % 3);
    const std::uint32_t b = t.at((on_edge + 2) % 3);
    std::vector<std::uint32_t> beside;
    for (const std::uint32_t other : around_.at(a)) {
      if (other != triangle &&
          std::ranges::find(surface_.triangles[other], b) != surface_.triangles[other].end()) {
        beside.push_back(other);
      }
    }
    if (beside.size() != 1) {
      return;
    }
    const std::uint32_t other = beside[0];
    const Triangle old = surface_.triangles[other];
    const std::uint32_t across = *std::ranges::find_if(
        old, [&](std::uint32_t vertex) { return vertex != a && vertex != b; });
    if (CornerOnEdge(old) != 3 || across == corner || NeighborsOf(corner).contains(across)) {
      return;
    }
    std::ranges::replace(surface_.triangles[other], a, corner);
    surface_.triangles[triangle] = old;
    std::ranges::replace(surface_.triangles[triangle], b, corner);
    surface_.sources[other].is_changed = true;
    surface_.sources[triangle] = surface_.sources[other];
    std::erase(around_.at(a), other);
    std::erase(around_.at(b), triangle);
    around_.at(corner).push_back(other);
    if (const auto found = around_.find(across); found != around_.end()) {
      found->second.push_back(triangle);
    }
  }

  // Also pairs that lie back to back, which joining makes of a tiny piece.
  void RemoveFlat() {
    if (!has_flat_) {
      return;
    }
    std::vector<std::pair<Triangle, std::uint32_t>> sorted;
    for (std::uint32_t i = 0; i < surface_.triangles.size(); ++i) {
      Triangle corners = surface_.triangles[i];
      if (corners[0] != corners[1] && around_.contains(corners[0]) &&
          around_.contains(corners[1]) && around_.contains(corners[2])) {
        std::ranges::sort(corners);
        sorted.emplace_back(corners, i);
      }
    }
    std::ranges::sort(sorted);
    for (std::size_t i = 0; i + 1 < sorted.size(); ++i) {
      Triangle& a = surface_.triangles[sorted[i].second];
      Triangle& b = surface_.triangles[sorted[i + 1].second];
      if (sorted[i].first == sorted[i + 1].first && IsTurned(a, b)) {
        a = b = {a[0], a[0], a[0]};
        ++i;
      }
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < surface_.triangles.size(); ++i) {
      if (surface_.triangles[i][0] != surface_.triangles[i][1]) {
        surface_.triangles[kept] = surface_.triangles[i];
        surface_.sources[kept] = surface_.sources[i];
        ++kept;
      }
    }
    surface_.triangles.resize(kept);
    surface_.sources.resize(kept);
  }

  // For two triangles with the same corners.
  static bool IsTurned(const Triangle& a, const Triangle& b) {
    const auto start = std::ranges::find(b, a[0]) - b.begin();
    return b.at(static_cast<std::size_t>(start + 1) % 3) != a[1];
  }

  // Triangles in one old triangle can have an edge between two points that are also joined on the
  // other side of a line. A new point in the middle of that edge separates them.
  void DivideCrowdedEdges() {
    struct Side {
      std::uint32_t low = 0;
      std::uint32_t high = 0;
      std::uint32_t source = 0;
      std::uint32_t triangle = 0;

      auto Key() const { return std::tuple(low, high, source, triangle); }
    };
    std::vector<Side> sides;
    for (std::uint32_t i = 0; i < surface_.triangles.size(); ++i) {
      if (!surface_.sources[i].is_changed) {
        continue;
      }
      const Triangle& t = surface_.triangles[i];
      for (std::size_t k = 0; k < 3; ++k) {
        const std::uint32_t a = t[k];
        const std::uint32_t b = t[(k + 1) % 3];
        sides.push_back({std::min(a, b), std::max(a, b), surface_.sources[i].triangle, i});
      }
    }
    std::ranges::sort(sides, {}, &Side::Key);
    std::vector<bool> is_divided(surface_.triangles.size());
    for (std::size_t start = 0; start < sides.size();) {
      std::size_t end = start;
      while (end < sides.size() && sides[end].low == sides[start].low &&
             sides[end].high == sides[start].high) {
        ++end;
      }
      std::size_t left = end - start;
      for (std::size_t i = start; i + 1 < end && left > 2; ++i) {
        const std::uint32_t a = sides[i].triangle;
        const std::uint32_t b = sides[i + 1].triangle;
        if (sides[i].source == sides[i + 1].source && !is_divided[a] && !is_divided[b]) {
          Divide(sides[i].low, sides[i].high, a, b);
          is_divided[a] = is_divided[b] = true;
          left -= 2;
          ++i;
        }
      }
      start = end;
    }
  }

  void Divide(std::uint32_t low, std::uint32_t high, std::uint32_t a, std::uint32_t b) {
    const auto middle =
        static_cast<std::uint32_t>(old_vertices_.size() + surface_.new_vertices.size());
    Vec3f place = ToFloat((ToDouble(PlaceOf(low)) + ToDouble(PlaceOf(high))) * 0.5);
    while (place == PlaceOf(low) || place == PlaceOf(high)) {
      place.x = std::nextafter(place.x, std::numeric_limits<float>::infinity());
    }
    surface_.new_vertices.push_back(place);
    for (const std::uint32_t triangle : {a, b}) {
      Triangle other = surface_.triangles[triangle];
      std::ranges::replace(other, low, middle);
      std::ranges::replace(surface_.triangles[triangle], high, middle);
      surface_.triangles.push_back(other);
      const TriangleSource source = surface_.sources[triangle];
      surface_.sources.push_back(source);
    }
  }

  std::span<const Vec3f> old_vertices_;
  double tolerance_;
  OuterSurface& surface_;
  // The triangles at each corner of those that were cut.
  std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> around_;
  bool has_flat_ = false;
};

}  // namespace

void TidyCuts(std::span<const Vec3f> old_vertices, double tolerance_mm, OuterSurface& surface) {
  Tidier(old_vertices, tolerance_mm, surface).Run();
}

}  // namespace mulciber
