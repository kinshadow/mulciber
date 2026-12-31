#include "core/geometry/joined_vertices.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <limits>
#include <numeric>
#include <utility>
#include <variant>

#include "core/geometry/sides.h"

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

std::size_t Hash(const Vec3f& v) {
  std::uint64_t hash = 0;
  for (const float value : {v.x, v.y, v.z}) {
    // Adding 0 turns -0 into 0, which is equal to it.
    hash = (hash ^ std::bit_cast<std::uint32_t>(value + 0.0F)) * 0x9E3779B97F4A7C15U;
    hash ^= hash >> 32U;
  }
  return static_cast<std::size_t>(hash);
}

// By the numbers of the corners.
bool IsClosed(const Mesh& mesh, MemoryBudget& memory) {
  if (std::ranges::any_of(mesh.triangles(), [](const Triangle& t) {
        return t[0] == t[1] || t[1] == t[2] || t[2] == t[0];
      })) {
    return false;
  }
  bool result = true;
  SideTable(mesh.triangles(), mesh.vertices().size(), memory)
      .ForEachEdge([&result](std::span<const SideTable::Entry> sides) {
        result = result && sides.size() == 2;
      });
  return result;
}

// Edges that don't have two of these triangles.
std::size_t CountFaults(const Mesh& mesh, std::span<const std::uint32_t> triangles,
                        std::span<const std::uint32_t> numbers) {
  std::vector<std::uint64_t> edges;
  edges.reserve(triangles.size() * 3);
  for (const std::uint32_t triangle : triangles) {
    const Triangle& t = mesh.triangles()[triangle];
    for (std::size_t i = 0; i < 3; ++i) {
      const std::uint32_t a = numbers[t.at(i)];
      const std::uint32_t b = numbers[t.at((i + 1) % 3)];
      edges.push_back(std::uint64_t{std::min(a, b)} << 32U | std::max(a, b));
    }
  }
  std::ranges::sort(edges);
  std::size_t result = 0;
  for (std::size_t from = 0; from < edges.size();) {
    std::size_t to = from + 1;
    while (to < edges.size() && edges[to] == edges[from]) {
      ++to;
    }
    result += to - from == 2 ? 0 : 1;
    from = to;
  }
  return result;
}

}  // namespace

std::vector<std::uint32_t> JoinVertices(std::span<const Vec3f> vertices) {
  const std::size_t capacity = std::bit_ceil(vertices.size() * 2);
  std::vector<std::uint32_t> table(capacity, kNone);
  std::vector<std::uint32_t> result(vertices.size());
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    std::size_t slot = Hash(vertices[i]) & (capacity - 1);
    while (table[slot] != kNone && vertices[table[slot]] != vertices[i]) {
      slot = (slot + 1) & (capacity - 1);
    }
    if (table[slot] == kNone) {
      table[slot] = static_cast<std::uint32_t>(i);
    }
    result[i] = table[slot];
  }
  return result;
}

std::vector<std::uint32_t> NumbersForEdges(const Mesh& mesh,
                                           std::span<const std::uint32_t> triangles) {
  std::vector<std::uint32_t> joined = JoinVertices(mesh.vertices());
  std::vector<std::uint32_t> own(joined.size());
  std::iota(own.begin(), own.end(), 0U);
  return own != joined && CountFaults(mesh, triangles, own) < CountFaults(mesh, triangles, joined)
             ? own
             : joined;
}

MeshPtr WithJoinedVertices(const Mesh& mesh, MemoryBudget& memory) {
  const std::size_t triangle_count = mesh.triangles().size();
  const std::size_t vertex_count = mesh.vertices().size();
  const MemoryClaim claim(memory, EstimateJoining(vertex_count) + vertex_count * sizeof(Vec3f) +
                                      triangle_count * sizeof(Triangle));
  const std::vector<std::uint32_t> numbers = JoinVertices(mesh.vertices());
  bool has_double = false;
  for (std::uint32_t i = 0; i < numbers.size(); ++i) {
    has_double = has_double || numbers[i] != i;
  }
  if (!has_double || IsClosed(mesh, memory)) {
    return nullptr;
  }
  std::vector<Triangle> triangles;
  triangles.reserve(triangle_count);
  for (const Triangle& t : mesh.triangles()) {
    triangles.push_back({numbers[t[0]], numbers[t[1]], numbers[t[2]]});
  }
  return std::get<MeshPtr>(
      Mesh::Create({mesh.vertices().begin(), mesh.vertices().end()}, std::move(triangles)));
}

}  // namespace mulciber
