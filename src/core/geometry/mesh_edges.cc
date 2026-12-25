#include "core/geometry/mesh_edges.h"

#include <algorithm>
#include <cstddef>
#include <span>

namespace mulciber {
namespace {

// Calls `visit` with the smaller and the larger vertex number of each side of each triangle.
template <typename Visit>
void ForEachSide(const Mesh& mesh, const Visit& visit) {
  for (const Triangle& triangle : mesh.triangles()) {
    for (std::size_t i = 0; i < 3; ++i) {
      const std::uint32_t a = triangle.at(i);
      const std::uint32_t b = triangle.at((i + 1) % 3);
      if (a != b) {
        visit(std::min(a, b), std::max(a, b));
      }
    }
  }
}

}  // namespace

std::vector<std::array<std::uint32_t, 2>> MeshEdges(const Mesh& mesh) {
  // Groups the larger numbers by the smaller one. That is much faster than sorting all edges, since
  // a vertex has only a few.
  std::vector<std::size_t> starts(mesh.vertices().size() + 1);
  ForEachSide(mesh, [&](std::uint32_t a, std::uint32_t /*b*/) { ++starts[a + 1]; });
  for (std::size_t i = 1; i < starts.size(); ++i) {
    starts[i] += starts[i - 1];
  }
  std::vector<std::uint32_t> others(starts.back());
  std::vector<std::size_t> next = starts;
  ForEachSide(mesh, [&](std::uint32_t a, std::uint32_t b) { others[next[a]++] = b; });

  std::vector<std::array<std::uint32_t, 2>> edges;
  edges.reserve(others.size() / 2 + 1);
  for (std::uint32_t a = 0; a + 1 < starts.size(); ++a) {
    const std::span group = std::span(others).subspan(starts[a], starts[a + 1] - starts[a]);
    std::ranges::sort(group);
    for (std::size_t i = 0; i < group.size(); ++i) {
      if (i == 0 || group[i] != group[i - 1]) {
        edges.push_back({a, group[i]});
      }
    }
  }
  return edges;
}

}  // namespace mulciber
