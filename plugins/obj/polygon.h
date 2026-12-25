#ifndef MULCIBER_PLUGINS_OBJ_POLYGON_H_
#define MULCIBER_PLUGINS_OBJ_POLYGON_H_

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "common/joined_positions.h"

namespace mulciber_plugins {

// Divides a polygon into triangles without adding corners. The results are indices into `corners`,
// and turn the same way. Works for polygons with notches. One that crosses itself gives something,
// with the right number of triangles.
std::vector<std::array<std::uint32_t, 3>> DividePolygon(std::span<const Position> corners);

}  // namespace mulciber_plugins

#endif  // MULCIBER_PLUGINS_OBJ_POLYGON_H_
