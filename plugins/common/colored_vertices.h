#ifndef MULCIBER_PLUGINS_COMMON_COLORED_VERTICES_H_
#define MULCIBER_PLUGINS_COMMON_COLORED_VERTICES_H_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "mulciber_plugin.hpp"

namespace mulciber_plugins {

using Rgba = std::array<std::uint8_t, 4>;

// Shown for what has no color, in files where everything must have one.
constexpr Rgba kNoColor = {204, 204, 204, 255};

// The surface of a part for formats that color vertices, not corners of triangles. A vertex whose
// corners have several colors is there once for each.
struct ColoredVertices {
  std::vector<float> positions;          // 3 for each vertex.
  std::vector<Rgba> colors;              // One for each vertex.
  std::vector<std::uint32_t> triangles;  // 3 vertices each.

  std::size_t size() const { return colors.size(); }
};

inline ColoredVertices ColorVertices(const mulciber_sdk::Part& part) {
  Rgba own = kNoColor;
  if (part.color != nullptr) {
    std::copy_n(part.color, own.size(), own.begin());
  }
  ColoredVertices result;
  if (part.corner_colors.empty()) {
    result.positions.assign(part.positions.begin(), part.positions.end());
    result.triangles.assign(part.triangles.begin(), part.triangles.end());
    result.colors.assign(part.positions.size() / 3, own);
    return result;
  }
  std::unordered_map<std::uint64_t, std::uint32_t> numbers;
  numbers.reserve(part.positions.size() / 3);
  result.triangles.reserve(part.triangles.size());
  for (std::size_t corner = 0; corner < part.triangles.size(); ++corner) {
    const std::size_t triangle = corner / 3;
    const auto colors = part.corner_colors.subspan(triangle * 12, 12);
    // All three are clear if the triangle has no color of its own.
    const bool has_color = colors[3] > 0 || colors[7] > 0 || colors[11] > 0;
    Rgba color = own;
    if (has_color) {
      std::ranges::copy(colors.subspan(corner % 3 * 4, 4), color.begin());
    }
    const std::uint32_t vertex = part.triangles[corner];
    const std::uint64_t key = std::uint64_t{vertex} << 32U | std::uint64_t{color[0]} << 24U |
                              std::uint64_t{color[1]} << 16U | std::uint64_t{color[2]} << 8U |
                              color[3];
    const auto [place, is_new] =
        numbers.try_emplace(key, static_cast<std::uint32_t>(result.colors.size()));
    if (is_new) {
      const auto position = part.positions.subspan(std::size_t{vertex} * 3, 3);
      result.positions.insert(result.positions.end(), position.begin(), position.end());
      result.colors.push_back(color);
    }
    result.triangles.push_back(place->second);
  }
  return result;
}

}  // namespace mulciber_plugins

#endif  // MULCIBER_PLUGINS_COMMON_COLORED_VERTICES_H_
