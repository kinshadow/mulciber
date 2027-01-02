#include "core/geometry/flat_faces.h"

#include <manifold/polygon.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <functional>
#include <limits>
#include <new>
#include <numeric>
#include <unordered_set>
#include <utility>

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

double AreaOf(const manifold::vec2& a, const manifold::vec2& b, const manifold::vec2& c) {
  return ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2;
}

}  // namespace

FlatFaces FindFlatFaces(std::span<const Vec3d> places, std::span<const Triangle> triangles,
                        std::span<const Vec3d> normals, std::span<const Side> across,
                        double rounding_mm) {
  std::vector<double> areas(triangles.size());
  for (std::size_t i = 0; i < triangles.size(); ++i) {
    const Triangle& t = triangles[i];
    const Vec3d& a = places[t[0]];
    areas[i] = Length(Cross(places[t[1]] - a, places[t[2]] - a));
  }
  std::vector<std::uint32_t> order(triangles.size());
  std::iota(order.begin(), order.end(), 0U);
  std::ranges::stable_sort(order, std::greater(), [&](std::uint32_t i) { return areas[i]; });
  FlatFaces result;
  result.numbers.assign(triangles.size(), kNone);
  std::vector<std::uint32_t> waiting;
  for (const std::uint32_t first : order) {
    if (result.numbers[first] != kNone) {
      continue;
    }
    const Vec3d& normal = normals[first];
    const Vec3d& start = places[triangles[first][0]];
    const auto number = static_cast<std::uint32_t>(result.members.size());
    std::vector<std::uint32_t>& members = result.members.emplace_back();
    result.largest.push_back(first);
    result.numbers[first] = number;
    waiting = {first};
    const auto is_in_plane = [&](std::uint32_t vertex) {
      return std::abs(Dot(places[vertex] - start, normal)) <= rounding_mm;
    };
    while (!waiting.empty()) {
      const std::uint32_t here = waiting.back();
      waiting.pop_back();
      members.push_back(here);
      for (Side side = here * 3; side < here * 3 + 3; ++side) {
        const std::uint32_t next = across[side] / 3;
        if (result.numbers[next] == kNone && Dot(normals[next], normal) > 0 &&
            std::ranges::all_of(triangles[next], is_in_plane)) {
          result.numbers[next] = number;
          waiting.push_back(next);
        }
      }
    }
  }
  return result;
}

void SpreadAlongEdges(const FlatFaces& faces, std::span<const Triangle> triangles,
                      std::span<const Side> across, std::span<const Vec3d> before,
                      std::span<Vec3d> places) {
  struct Corner {
    std::array<std::uint32_t, 2> faces = {kNone, kNone};
    bool has_more_faces = false;
    std::array<std::uint32_t, 2> neighbors = {kNone, kNone};  // Along the edge.
  };
  std::vector<Corner> corners(places.size());
  const auto add = [](std::array<std::uint32_t, 2>& list, std::uint32_t value) {
    for (std::uint32_t& entry : list) {
      if (entry == kNone || entry == value) {
        entry = value;
        return true;
      }
    }
    return false;
  };
  for (Side side = 0; side < across.size(); ++side) {
    const std::uint32_t from = SideStart(triangles, side);
    const std::uint32_t to = SideEnd(triangles, side);
    const std::uint32_t face = faces.numbers[side / 3];
    Corner& corner = corners[from];
    corner.has_more_faces = !add(corner.faces, face) || corner.has_more_faces;
    if (faces.numbers[across[side] / 3] != face) {
      add(corner.neighbors, to);
      add(corners[to].neighbors, from);
    }
  }
  const auto is_between = [&](std::uint32_t vertex) {
    return !corners[vertex].has_more_faces && corners[vertex].neighbors[1] != kNone;
  };
  std::vector<std::uint8_t> is_done(places.size());
  std::vector<std::uint32_t> line;
  for (std::uint32_t middle = 0; middle < corners.size(); ++middle) {
    if (is_done[middle] != 0 || !is_between(middle)) {
      continue;
    }
    line = {middle};
    bool is_ring = false;
    for (const std::size_t way : {0U, 1U}) {
      std::uint32_t last = middle;
      std::uint32_t here = corners[middle].neighbors.at(way);
      while (is_between(here) && here != middle) {
        line.push_back(here);
        const auto& both = corners[here].neighbors;
        const std::uint32_t next = both[0] == last ? both[1] : both[0];
        last = here;
        here = next;
      }
      is_ring = is_ring || here == middle;
      line.push_back(here);
      if (way == 0) {
        std::ranges::reverse(line);
      }
    }
    for (const std::uint32_t vertex : line) {
      is_done[vertex] = 1;
    }
    const std::uint32_t start = line.front();
    const std::uint32_t end = line.back();
    const Vec3d way = before[end] - before[start];
    const double length = Dot(way, way);
    if (is_ring || !(length > 0)) {
      continue;
    }
    for (const std::uint32_t vertex : line) {
      if (vertex != start && vertex != end) {
        const double part = std::clamp(Dot(before[vertex] - before[start], way) / length, 0.0, 1.0);
        places[vertex] = places[start] + (places[end] - places[start]) * part;
      }
    }
  }
}

std::vector<Triangle> FillFlatFace(const FlatFaces& faces, std::uint32_t face,
                                   std::span<const Triangle> triangles,
                                   std::span<const Side> across, std::span<const Vec3d> places,
                                   const Vec3d& normal) {
  const Vec3d along = std::abs(normal.x) < 0.6 ? Vec3d{1, 0, 0} : Vec3d{0, 1, 0};
  const Vec3d x = Normalized(Cross(along, normal));
  const Vec3d y = Cross(normal, x);
  const auto flat = [&](std::uint32_t vertex) {
    return manifold::vec2(Dot(places[vertex], x), Dot(places[vertex], y));
  };
  const auto is_border = [&](Side side) { return faces.numbers[across[side] / 3] != face; };
  manifold::PolygonsIdx outline;
  std::unordered_set<Side> done;
  double area = 0;
  double rough_area = 0;
  for (const std::uint32_t triangle : faces.members[face]) {
    for (Side start = triangle * 3; start < triangle * 3 + 3; ++start) {
      if (!is_border(start) || done.contains(start)) {
        continue;
      }
      manifold::SimplePolygonIdx loop;
      Side side = start;
      do {
        done.insert(side);
        const std::uint32_t vertex = SideStart(triangles, side);
        loop.push_back({flat(vertex), static_cast<int>(vertex)});
        // Around its end, to the next one on the border.
        side = NextSide(side);
        while (!is_border(side)) {
          side = NextSide(across[side]);
        }
      } while (side != start);
      for (std::size_t i = 1; i + 1 < loop.size(); ++i) {
        const double part = AreaOf(loop[0].pos, loop[i].pos, loop[i + 1].pos);
        area += part;
        rough_area += std::abs(part);
      }
      outline.push_back(std::move(loop));
    }
  }
  std::vector<Triangle> result;
  try {
    double sum = 0;
    for (const manifold::ivec3& t : manifold::TriangulateIdx(outline)) {
      const Triangle now = {static_cast<std::uint32_t>(t[0]), static_cast<std::uint32_t>(t[1]),
                            static_cast<std::uint32_t>(t[2])};
      sum += std::abs(AreaOf(flat(now[0]), flat(now[1]), flat(now[2])));
      result.push_back(now);
    }
    // More than that if some of them lie on others.
    constexpr double kSame = 1e-6;
    if (!(area > 0) || sum - area > kSame * rough_area) {
      result.clear();
    }
  } catch (const std::bad_alloc&) {
    throw;
  } catch (const std::exception&) {
    result.clear();
  }
  return result;
}

}  // namespace mulciber
