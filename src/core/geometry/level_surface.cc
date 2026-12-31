#include "core/geometry/level_surface.h"

#include <meshoptimizer.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <tuple>
#include <utility>
#include <variant>

#include "core/geometry/parallel.h"

namespace mulciber {
namespace {

using GridPoint = std::array<std::int64_t, 3>;

constexpr double kNoLimit = std::numeric_limits<double>::infinity();

// Where the surface passes between two corners of a cube. Corner numbers have one bit for each
// axis, and the first is always the lower one.
struct Crossing {
  std::uint8_t low = 0;
  std::uint8_t high = 0;
};

// A cube is divided into six tetrahedra around its diagonal, which makes a closed surface in all
// cases. For each of them, the triangles for every way in which its corners can be in the cavity.
class TetrahedronTable {
 public:
  struct Case {
    std::array<std::array<Crossing, 3>, 2> triangles;
    std::size_t count = 0;
  };

  static constexpr std::array<std::array<std::uint8_t, 4>, 6> kCorners = {
      {{0, 1, 3, 7}, {0, 3, 2, 7}, {0, 2, 6, 7}, {0, 6, 4, 7}, {0, 4, 5, 7}, {0, 5, 1, 7}}};

  TetrahedronTable() {
    for (std::size_t i = 0; i < kCorners.size(); ++i) {
      for (std::size_t mask = 1; mask < 15; ++mask) {
        cases_.at(i).at(mask) = MakeCase(kCorners.at(i), mask);
      }
    }
  }

  // Bit i of `mask` is for corner i of the tetrahedron.
  const Case& at(std::size_t tetrahedron, std::size_t mask) const {
    return cases_[tetrahedron][mask];
  }

 private:
  static Vec3d PositionOf(std::uint8_t corner) {
    return {static_cast<double>(corner & 1U), static_cast<double>((corner >> 1U) & 1U),
            static_cast<double>(corner >> 2U)};
  }

  static Case MakeCase(const std::array<std::uint8_t, 4>& corners, std::size_t mask) {
    std::vector<std::uint8_t> in;
    std::vector<std::uint8_t> out;
    for (std::size_t i = 0; i < 4; ++i) {
      ((mask >> i) % 2 == 1 ? in : out).push_back(corners.at(i));
    }
    using Pair = std::array<std::uint8_t, 2>;
    std::vector<std::array<Pair, 3>> triangles;
    if (in.size() == 1) {
      triangles = {{Pair{in[0], out[0]}, Pair{in[0], out[1]}, Pair{in[0], out[2]}}};
    } else if (out.size() == 1) {
      triangles = {{Pair{in[0], out[0]}, Pair{in[1], out[0]}, Pair{in[2], out[0]}}};
    } else {
      triangles = {{Pair{in[0], out[0]}, Pair{in[0], out[1]}, Pair{in[1], out[1]}},
                   {Pair{in[0], out[0]}, Pair{in[1], out[1]}, Pair{in[1], out[0]}}};
    }
    Case result;
    for (const std::array<Pair, 3>& triangle : triangles) {
      std::array<Vec3d, 3> middles;
      std::array<Crossing, 3> crossings;
      for (std::size_t i = 0; i < 3; ++i) {
        const auto [a, b] = triangle.at(i);
        middles.at(i) = (PositionOf(a) + PositionOf(b)) * 0.5;
        crossings.at(i) = {std::min(a, b), std::max(a, b)};
      }
      const Vec3d normal = Cross(middles[1] - middles[0], middles[2] - middles[0]);
      if (Dot(normal, PositionOf(out[0]) - PositionOf(in[0])) < 0) {
        std::swap(crossings[1], crossings[2]);
      }
      result.triangles.at(result.count++) = crossings;
    }
    return result;
  }

  std::array<std::array<Case, 16>, 6> cases_;
};

// Distances are only calculated in blocks of the grid that the new surface may pass through.
class Grid {
 public:
  Grid(const SurfaceFinder& surface, const Bounds& bounds, const LevelOptions& options)
      : surface_(surface), options_(options), level_(options.distance_mm), step_(options.step_mm) {
    // Off the middle, so that points of the grid are rarely at the exact distance.
    constexpr double kShift = 0.137;
    const double around = options.margin_mm + step_;
    origin_ = bounds.minimum - Vec3d{1, 1, 1} * (around + step_ * kShift);
    const Vec3d size = bounds.maximum - origin_;
    const double most = std::max({size.x, size.y, size.z}) + around;
    while (static_cast<double>(root_size_) * step_ < most) {
      root_size_ *= 2;
    }
  }

  LevelSurface Make() {
    const std::vector<GridPoint> blocks = FindBlocks();
    std::vector<Piece> pieces(blocks.size());
    ForEachInParallel(
        blocks.size(), [&](std::size_t i) { pieces[i] = MakePiece(blocks[i]); }, Report(0.15, 0.9));
    Join(pieces);
    return std::move(result_);
  }

 private:
  static constexpr std::int64_t kBlock = 4;  // Cubes on each side of a block.
  static constexpr std::size_t kPoints = kBlock + 1;

  // The surface within a block. Each vertex is on an edge of a tetrahedron, which has a number.
  struct Piece {
    std::vector<std::uint64_t> edges;
    std::vector<Vec3d> vertices;
    std::vector<std::array<std::uint16_t, 3>> triangles;
  };

  // Shows progress in a part of this work.
  std::function<void(double)> Report(double from, double to) const {
    return [this, from, to](double part) { options_.report(from + (to - from) * part); };
  }

  Vec3d PositionOf(const GridPoint& p) const {
    return origin_ +
           Vec3d{static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2])} *
               step_;
  }

  std::uint64_t NumberOf(const GridPoint& p) const {
    const std::int64_t row = root_size_ + 1;
    return static_cast<std::uint64_t>(p[0] + row * (p[1] + row * p[2]));
  }

  // Whether the new surface may pass through a cube of the grid.
  bool MayPass(const GridPoint& corner, std::int64_t size) const {
    const double half = static_cast<double>(size) * step_ / 2;
    const Vec3d middle = PositionOf(corner) + Vec3d{half, half, half};
    const double reach = half * std::sqrt(3.0) * 1.001;
    const double distance = surface_.NearestTo(middle, level_ + reach * 1.01).distance;
    if (std::abs(distance - level_) > reach) {
      return false;
    }
    // All of it is on one side.
    return distance <= reach || !options_.is_wanted || options_.is_wanted(middle);
  }

  std::vector<GridPoint> FindBlocks() const {
    std::vector<GridPoint> found = {{0, 0, 0}};
    std::int64_t size = root_size_;
    while (true) {
      std::vector<std::uint8_t> is_kept(found.size());
      ForEachInParallel(
          found.size(), [&](std::size_t i) { is_kept[i] = MayPass(found[i], size) ? 1 : 0; },
          Report(0, 0.15));
      std::vector<GridPoint> kept;
      for (std::size_t i = 0; i < found.size(); ++i) {
        if (is_kept[i] != 0) {
          kept.push_back(found[i]);
        }
      }
      if (size == kBlock) {
        return kept;
      }
      size /= 2;
      found.clear();
      found.reserve(kept.size() * 8);
      for (const GridPoint& p : kept) {
        for (std::int64_t child = 0; child < 8; ++child) {
          found.push_back({p[0] + size * (child % 2), p[1] + size * (child / 2 % 2),
                           p[2] + size * (child / 4)});
        }
      }
    }
  }

  Piece MakePiece(const GridPoint& corner) const {
    static const TetrahedronTable table;
    const auto index = [](std::size_t x, std::size_t y, std::size_t z) {
      return x + kPoints * (y + kPoints * z);
    };
    std::array<double, kPoints * kPoints * kPoints> depths{};  // Positive beyond the level.
    double before = kNoLimit;
    for (std::size_t z = 0; z < kPoints; ++z) {
      for (std::size_t y = 0; y < kPoints; ++y) {
        for (std::size_t x = 0; x < kPoints; ++x) {
          const Vec3d place = PositionOf({corner[0] + static_cast<std::int64_t>(x),
                                          corner[1] + static_cast<std::int64_t>(y),
                                          corner[2] + static_cast<std::int64_t>(z)});
          // From one point to the next, it can't grow by more than the step.
          const double limit = x == 0 ? kNoLimit : before + step_ * 1.01;
          before = surface_.NearestTo(place, limit).distance;
          depths[index(x, y, z)] = before - level_;
        }
      }
    }
    constexpr std::uint16_t kNone = 0xFFFF;
    // For each point, the vertices on the edges to the points above it.
    std::array<std::uint16_t, kPoints * kPoints * kPoints * 8> known{};
    known.fill(kNone);
    Piece piece;
    const auto vertex = [&](std::size_t x, std::size_t y, std::size_t z, const Crossing& crossing) {
      const auto corner_at = [&](std::uint8_t c) {
        return std::array<std::size_t, 3>{x + (c & 1U), y + ((c >> 1U) & 1U), z + (c >> 2U)};
      };
      const auto low = corner_at(crossing.low);
      const auto high = corner_at(crossing.high);
      const auto direction = static_cast<std::size_t>(crossing.high - crossing.low);
      std::uint16_t& number = known[index(low[0], low[1], low[2]) * 8 + direction];
      if (number == kNone) {
        number = static_cast<std::uint16_t>(piece.vertices.size());
        const auto on_grid = [&](const std::array<std::size_t, 3>& p) {
          return GridPoint{corner[0] + static_cast<std::int64_t>(p[0]),
                           corner[1] + static_cast<std::int64_t>(p[1]),
                           corner[2] + static_cast<std::int64_t>(p[2])};
        };
        const double from = depths[index(low[0], low[1], low[2])];
        const double to = depths[index(high[0], high[1], high[2])];
        const Vec3d start = PositionOf(on_grid(low));
        piece.vertices.push_back(start +
                                 (PositionOf(on_grid(high)) - start) * (from / (from - to)));
        piece.edges.push_back(NumberOf(on_grid(low)) * 8 + direction);
      }
      return number;
    };
    for (std::size_t z = 0; z < kPoints - 1; ++z) {
      for (std::size_t y = 0; y < kPoints - 1; ++y) {
        for (std::size_t x = 0; x < kPoints - 1; ++x) {
          std::size_t inside = 0;  // One bit for each corner.
          for (std::size_t c = 0; c < 8; ++c) {
            if (depths[index(x + c % 2, y + c / 2 % 2, z + c / 4)] > 0) {
              inside |= std::size_t{1} << c;
            }
          }
          if (inside == 0 || inside == 255) {
            continue;
          }
          for (std::size_t t = 0; t < TetrahedronTable::kCorners.size(); ++t) {
            std::size_t mask = 0;
            for (std::size_t i = 0; i < 4; ++i) {
              mask |= ((inside >> TetrahedronTable::kCorners[t][i]) & 1U) << i;
            }
            const TetrahedronTable::Case& found = table.at(t, mask);
            for (std::size_t i = 0; i < found.count; ++i) {
              const auto& [a, b, c] = found.triangles[i];
              piece.triangles.push_back(
                  {vertex(x, y, z, a), vertex(x, y, z, b), vertex(x, y, z, c)});
            }
          }
        }
      }
    }
    return piece;
  }

  // Makes one mesh of all pieces. Those next to each other have the same vertices at their border.
  void Join(const std::vector<Piece>& pieces) {
    std::vector<std::uint64_t> edges;
    std::size_t triangle_count = 0;
    std::size_t edge_count = 0;
    for (const Piece& piece : pieces) {
      edge_count += piece.edges.size();
      triangle_count += piece.triangles.size();
    }
    edges.reserve(edge_count);
    for (const Piece& piece : pieces) {
      edges.insert(edges.end(), piece.edges.begin(), piece.edges.end());
    }
    std::ranges::sort(edges);
    const auto doubles = std::ranges::unique(edges);
    edges.erase(doubles.begin(), doubles.end());
    options_.report(0.9);
    result_.places.resize(edges.size());
    result_.triangles.reserve(triangle_count);
    for (const Piece& piece : pieces) {
      std::vector<std::uint32_t> numbers;
      numbers.reserve(piece.edges.size());
      for (std::size_t i = 0; i < piece.edges.size(); ++i) {
        const auto at = std::ranges::lower_bound(edges, piece.edges[i]) - edges.begin();
        numbers.push_back(static_cast<std::uint32_t>(at));
        result_.places[static_cast<std::size_t>(at)] = piece.vertices[i];
      }
      for (const auto& [a, b, c] : piece.triangles) {
        result_.triangles.push_back({numbers[a], numbers[b], numbers[c]});
      }
    }
  }

  const SurfaceFinder& surface_;
  const LevelOptions& options_;
  double level_;
  double step_;
  Vec3d origin_;
  std::int64_t root_size_ = kBlock;
  LevelSurface result_;
};

// Moves vertices at exactly the same place apart by as little as possible, since the simplifier
// would take them for one.
void Separate(std::vector<Vec3f>& vertices) {
  std::vector<std::uint32_t> order(vertices.size());
  std::iota(order.begin(), order.end(), 0U);
  const auto key = [&](std::uint32_t i) {
    return std::tuple(vertices[i].x, vertices[i].y, vertices[i].z);
  };
  constexpr int kRounds = 8;
  bool has_doubles = true;
  for (int round = 0; has_doubles && round < kRounds; ++round) {
    has_doubles = false;
    std::ranges::sort(order, {}, key);
    for (std::size_t i = order.size(); i-- > 1;) {
      if (vertices[order[i]] == vertices[order[i - 1]]) {
        float& x = vertices[order[i]].x;
        x = std::nextafter(x, std::numeric_limits<float>::infinity());
        has_doubles = true;
      }
    }
  }
}

// The corners of edges that don't have exactly one triangle on each side.
std::vector<std::uint32_t> FindFaults(std::span<const std::uint32_t> corners) {
  std::vector<std::uint64_t> edges;
  edges.reserve(corners.size());
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const std::uint32_t from = corners[i];
    const std::uint32_t to = corners[i % 3 == 2 ? i - 2 : i + 1];
    // Both directions of an edge are next to each other after sorting.
    edges.push_back((std::uint64_t{std::min(from, to)} << 32U | std::max(from, to)) ^
                    (from < to ? 0 : std::uint64_t{1} << 63U));
  }
  constexpr std::uint64_t kDirection = std::uint64_t{1} << 63U;
  std::ranges::sort(edges, {}, [](std::uint64_t e) { return std::rotl(e, 1); });
  std::vector<std::uint32_t> result;
  for (std::size_t i = 0; i < edges.size();) {
    std::size_t end = i;
    std::size_t forward = 0;
    while (end < edges.size() && (edges[end] & ~kDirection) == (edges[i] & ~kDirection)) {
      if ((edges[end] & kDirection) == 0) {
        ++forward;
      }
      ++end;
    }
    if (end - i != 2 || forward != 1) {
      result.push_back(static_cast<std::uint32_t>((edges[i] & ~kDirection) >> 32U));
      result.push_back(static_cast<std::uint32_t>(edges[i]));
    }
    i = end;
  }
  return result;
}

}  // namespace

LevelSurface MakeLevelSurface(const SurfaceFinder& surface, const Bounds& bounds,
                              const LevelOptions& options) {
  return Grid(surface, bounds, options).Make();
}

std::vector<Vec3f> MovedToLevel(const SurfaceFinder& surface, std::span<const Vec3d> places,
                                double distance_mm, double step_mm,
                                const std::function<void(double)>& report) {
  std::vector<Vec3f> result(places.size());
  ForEachInParallel(
      places.size(),
      [&](std::size_t i) {
        constexpr int kRounds = 3;
        Vec3d place = places[i];
        for (int round = 0; round < kRounds; ++round) {
          const NearestPlace nearest = surface.NearestTo(place, distance_mm + 2 * step_mm);
          if (nearest.distance >= distance_mm + 2 * step_mm || nearest.distance <= 0) {
            break;
          }
          // Not far, so that triangles don't turn over.
          const double move =
              std::clamp(distance_mm - nearest.distance, -0.3 * step_mm, 0.3 * step_mm);
          place = place + (place - nearest.point) * (move / nearest.distance);
        }
        result[i] = ToFloat(place);
      },
      report);
  return result;
}

MeshPtr SimplifiedClosed(std::vector<Vec3f> old_vertices, std::span<const Triangle> old_triangles,
                         double error_mm) {
  Separate(old_vertices);
  std::vector<std::uint32_t> all;
  all.reserve(old_triangles.size() * 3);
  for (const Triangle& t : old_triangles) {
    all.insert(all.end(), t.begin(), t.end());
  }
  // A few places may come out with edges that have too many triangles. These are left as they were.
  constexpr int kTries = 6;
  std::vector<std::uint8_t> is_locked(old_vertices.size());
  std::vector<std::uint32_t> corners;
  for (int i = 0; i < kTries; ++i) {
    corners = all;
    corners.resize(meshopt_simplifyWithAttributes(
        corners.data(), corners.data(), corners.size(), &old_vertices.front().x,
        old_vertices.size(), sizeof(Vec3f), nullptr, 0, nullptr, 0, is_locked.data(), 0,
        static_cast<float>(error_mm), meshopt_SimplifyErrorAbsolute, nullptr));
    const std::vector<std::uint32_t> faults = FindFaults(corners);
    if (faults.empty()) {
      break;
    }
    // With what is around them.
    constexpr int kRings = 2;
    std::vector<std::uint8_t> is_near(old_vertices.size());
    for (const std::uint32_t vertex : faults) {
      is_near[vertex] = 1;
    }
    for (int ring = 0; ring < kRings; ++ring) {
      std::vector<std::uint8_t> next = is_near;
      for (const Triangle& t : old_triangles) {
        if ((is_near[t[0]] | is_near[t[1]] | is_near[t[2]]) != 0) {
          next[t[0]] = next[t[1]] = next[t[2]] = 1;
        }
      }
      is_near = std::move(next);
    }
    for (std::size_t vertex = 0; vertex < is_near.size(); ++vertex) {
      is_locked[vertex] = std::max(is_locked[vertex], is_near[vertex]);
    }
  }
  std::vector<Vec3f> vertices(old_vertices.size());
  vertices.resize(meshopt_optimizeVertexFetch(vertices.data(), corners.data(), corners.size(),
                                              old_vertices.data(), old_vertices.size(),
                                              sizeof(Vec3f)));
  std::vector<Triangle> triangles;
  triangles.reserve(corners.size() / 3);
  for (std::size_t i = 0; i < corners.size(); i += 3) {
    triangles.push_back({corners[i], corners[i + 1], corners[i + 2]});
  }
  auto mesh = Mesh::Create(std::move(vertices), std::move(triangles));
  return std::holds_alternative<MeshPtr>(mesh) ? std::get<MeshPtr>(std::move(mesh)) : nullptr;
}

}  // namespace mulciber
