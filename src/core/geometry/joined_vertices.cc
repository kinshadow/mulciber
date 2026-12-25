#include "core/geometry/joined_vertices.h"

#include <bit>
#include <cstddef>
#include <limits>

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

}  // namespace mulciber
