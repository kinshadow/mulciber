#include "core/geometry/border_loops.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <utility>

namespace mulciber {
namespace {

using Edge = std::array<std::uint32_t, 2>;

}  // namespace

std::vector<BorderLoop> BorderLoops(std::span<const Triangle> triangles) {
  std::map<Edge, std::uint32_t> single;
  {
    std::vector<std::pair<Edge, std::uint32_t>> edges;
    edges.reserve(triangles.size() * 3);
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      for (std::size_t side = 0; side < 3; ++side) {
        edges.push_back({{triangles[i].at(side), triangles[i].at((side + 1) % 3)}, i});
      }
    }
    std::ranges::sort(edges);
    const auto has_other = [&](const Edge& edge) {
      const auto found =
          std::ranges::lower_bound(edges, Edge{edge[1], edge[0]}, {},
                                   [](const auto& entry) -> const Edge& { return entry.first; });
      return found != edges.end() && found->first == Edge{edge[1], edge[0]};
    };
    for (const auto& [edge, triangle] : edges) {
      if (edge[0] != edge[1] && !has_other(edge)) {
        single.try_emplace(edge, triangle);
      }
    }
  }
  std::vector<BorderLoop> loops;
  while (!single.empty()) {
    BorderLoop path;
    std::map<std::uint32_t, std::size_t> places;  // Of the corners in the path.
    std::uint32_t corner = single.begin()->first[0];
    for (;;) {
      if (const auto place = places.find(corner); place != places.end()) {
        // Back at a corner, so what came since then is an opening.
        const auto start = static_cast<std::ptrdiff_t>(place->second);
        BorderLoop loop;
        loop.corners.assign(path.corners.begin() + start, path.corners.end());
        loop.triangles.assign(path.triangles.begin() + start, path.triangles.end());
        for (const std::uint32_t done : loop.corners) {
          places.erase(done);
        }
        path.corners.resize(static_cast<std::size_t>(start));
        path.triangles.resize(static_cast<std::size_t>(start));
        loops.push_back(std::move(loop));
      }
      const auto next = single.lower_bound({corner, 0});
      if (next == single.end() || next->first[0] != corner) {
        break;  // Around, or at another fault of the mesh.
      }
      places[corner] = path.corners.size();
      path.corners.push_back(corner);
      path.triangles.push_back(next->second);
      corner = next->first[1];
      single.erase(next);
    }
  }
  return loops;
}

}  // namespace mulciber
