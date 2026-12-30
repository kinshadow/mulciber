#include "core/geometry/shell_facts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <utility>

#include "core/geometry/memory_budget.h"
#include "core/geometry/shells.h"
#include "core/geometry/sides.h"

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = MeshElements::kNone;

bool HasThreeCorners(const Triangle& triangle) {
  return triangle[0] != triangle[1] && triangle[1] != triangle[2] && triangle[2] != triangle[0];
}

// Counts the outlines of open edges in each shell. Open edges with a vertex in common belong
// together.
void CountHoles(const MeshElements& elements, std::vector<std::array<std::uint32_t, 2>> open,
                std::vector<ShellFacts>& facts) {
  std::ranges::sort(open);  // By shell first.
  std::vector<std::uint32_t> parents(open.size());
  std::iota(parents.begin(), parents.end(), 0U);
  const auto find = [&parents](std::uint32_t item) {
    while (parents[item] != item) {
      parents[item] = parents[parents[item]];
      item = parents[item];
    }
    return item;
  };
  // The last open edge that was seen at a vertex.
  std::vector<std::uint32_t> last(elements.CountOf(ElementKind::kVertex), kNone);
  for (std::uint32_t i = 0; i < open.size(); ++i) {
    const auto [shell, edge] = open[i];
    ++facts[shell].holes;
    for (const std::uint32_t vertex : elements.edges()[edge]) {
      std::uint32_t& other = last[vertex];
      if (other != kNone && open[other][0] == shell) {
        const std::uint32_t a = find(other);
        const std::uint32_t b = find(i);
        if (a != b) {
          parents[std::max(a, b)] = std::min(a, b);
          --facts[shell].holes;
        }
      }
      other = i;
    }
  }
}

void CountDuplicates(const MeshElements& elements, std::vector<ShellFacts>& facts) {
  std::vector<std::array<std::uint32_t, 4>> faces;  // The last is the number of the triangle.
  faces.reserve(elements.triangles().size());
  for (std::uint32_t i = 0; i < elements.triangles().size(); ++i) {
    Triangle corners = elements.triangles()[i];
    if (HasThreeCorners(corners)) {
      std::ranges::sort(corners);
      faces.push_back({corners[0], corners[1], corners[2], i});
    }
  }
  std::ranges::sort(faces);
  for (std::size_t i = 1; i < faces.size(); ++i) {
    if (std::equal(faces[i].begin(), faces[i].begin() + 3, faces[i - 1].begin())) {
      ++facts[elements.ShellOf(faces[i][3])].duplicate_faces;
    }
  }
}

// For each shell, true if it is inside an odd number of others.
std::vector<std::uint8_t> FindInside(const MeshElements& elements) {
  std::vector<std::uint8_t> result(elements.CountOf(ElementKind::kShell), 0);
  if (result.size() < 2) {
    return result;
  }
  std::vector<Triangle> triangles;
  std::vector<std::uint32_t> shells;  // Of each of these.
  triangles.reserve(elements.triangles().size());
  shells.reserve(elements.triangles().size());
  for (std::uint32_t i = 0; i < elements.triangles().size(); ++i) {
    if (HasThreeCorners(elements.triangles()[i])) {
      triangles.push_back(elements.triangles()[i]);
      shells.push_back(elements.ShellOf(i));
    }
  }
  std::vector<Vec3f> vertices;
  vertices.reserve(elements.CountOf(ElementKind::kVertex));
  for (std::uint32_t i = 0; i < elements.CountOf(ElementKind::kVertex); ++i) {
    vertices.push_back(elements.Position(i));
  }
  MemoryBudget memory;
  const SideTable table(triangles, vertices.size(), memory);
  const Shells found = FindShells(vertices, triangles, table.Across(memory), memory, [] {});
  for (const Shells::Shell& shell : found.shells) {
    std::size_t depth = 0;
    for (std::uint32_t around = shell.around; around != Shells::kNone;
         around = found.shells[around].around) {
      ++depth;
    }
    result[shells[shell.first_triangle]] = depth % 2 == 1 ? 1 : 0;
  }
  return result;
}

}  // namespace

double ShellFacts::LongestSide() const {
  const Vec3d size = bounds.size();
  return std::max({size.x, size.y, size.z});
}

std::vector<ShellFacts> FindShellFacts(const MeshElements& elements, const Matrix4& world) {
  std::vector<ShellFacts> result(elements.CountOf(ElementKind::kShell));
  const std::span<const Triangle> triangles = elements.triangles();
  std::vector<Vec3d> starts(result.size());       // One corner of each.
  std::vector<double> volumes(result.size(), 0);  // In the mesh, and with a sign.
  std::vector<std::uint8_t> is_open(result.size(), 0);
  std::vector<std::array<std::uint32_t, 2>> open;  // Shells and edges.
  // The same for each side on such an edge, and 1 if it goes upward.
  std::vector<std::array<std::uint32_t, 3>> crowded;
  // For each edge, the first triangle that has it, and whether that goes along it upward.
  std::vector<std::uint32_t> first(elements.edges().size(), kNone);
  std::vector<std::uint8_t> is_up(elements.edges().size(), 0);
  for (std::uint32_t i = 0; i < triangles.size(); ++i) {
    const std::uint32_t shell = elements.ShellOf(i);
    ShellFacts& facts = result[shell];
    for (std::size_t k = 0; k < 3; ++k) {
      const std::uint32_t vertex = triangles[i].at(k);
      const Vec3d position = ToDouble(elements.Position(vertex));
      const Vec3d place = world.TransformPoint(position);
      if (facts.triangle_count == 0 && k == 0) {
        starts[shell] = position;
        facts.bounds = {place, place};
      }
      facts.bounds = facts.bounds.MergedWith({place, place});

      const std::uint32_t edge = elements.EdgesOf(i).at(k);
      if (edge == kNone) {
        continue;
      }
      const std::size_t count = elements.TriangleCountOf(edge);
      const bool goes_up = elements.edges()[edge][0] == vertex;
      if (count == 1) {
        is_open[shell] = 1;
        open.push_back({shell, edge});
      } else if (count > 2) {
        crowded.push_back({shell, edge, goes_up ? 1U : 0U});
      } else if (first[edge] == kNone) {
        first[edge] = i;
        is_up[edge] = goes_up ? 1 : 0;
      } else if ((is_up[edge] != 0) == goes_up) {
        ++facts.misfacing_edges;
      }
    }
    ++facts.triangle_count;
    const auto corner = [&](std::size_t k) {
      return ToDouble(elements.Position(triangles[i].at(k))) - starts[shell];
    };
    volumes[shell] += Dot(corner(0), Cross(corner(1), corner(2))) / 6;
  }
  CountHoles(elements, std::move(open), result);
  std::ranges::sort(crowded);
  for (std::size_t i = 0; i < crowded.size();) {
    const auto [shell, edge, is_first_up] = crowded[i];
    std::size_t end = i + 1;
    while (end < crowded.size() && crowded[end][0] == shell && crowded[end][1] == edge) {
      ++end;
    }
    if (end - i != 2 || crowded[i + 1][2] == is_first_up) {
      is_open[shell] = 1;
      ++result[shell].crowded_edges;
    }
    i = end;
  }
  CountDuplicates(elements, result);
  const std::vector<std::uint8_t> is_inside = FindInside(elements);
  const Vec3d zero = world.TransformPoint({0, 0, 0});
  const double scale = std::abs(
      Dot(world.TransformPoint({1, 0, 0}) - zero,
          Cross(world.TransformPoint({0, 1, 0}) - zero, world.TransformPoint({0, 0, 1}) - zero)));
  for (std::size_t i = 0; i < result.size(); ++i) {
    ShellFacts& facts = result[i];
    if (is_open[i] != 0 || facts.misfacing_edges > 0) {
      continue;
    }
    facts.volume_mm3 = std::abs(volumes[i]) * scale;
    if (is_inside[i] != 0) {
      facts.place = volumes[i] < 0 ? ShellFacts::Place::kCavity : ShellFacts::Place::kInside;
    } else {
      facts.is_inside_out = volumes[i] < 0;
    }
  }
  return result;
}

}  // namespace mulciber
