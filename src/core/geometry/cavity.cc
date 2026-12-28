#include "core/geometry/cavity.h"

#include <meshoptimizer.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <exception>
#include <functional>
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/box_tree.h"
#include "core/geometry/nearest.h"
#include "core/geometry/parallel.h"

namespace mulciber {
namespace {

using GridPoint = std::array<std::int64_t, 3>;

constexpr double kNoLimit = std::numeric_limits<double>::infinity();
// So that rounding never leaves out the nearest triangle. Points of the grid that two blocks share
// must have exactly the same distance in both.
constexpr double kMargin = 1 + 1e-9;

struct Canceled : std::exception {};

double At(const Vec3d& v, std::size_t axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

Vec3d NearestOnFacet(const Vec3d& p, const Facet& facet) {
  const auto& [a, b, c] = facet;
  const Vec3d ab = b - a;
  const Vec3d ac = c - a;
  const double ab_a = Dot(ab, p - a);
  const double ac_a = Dot(ac, p - a);
  if (ab_a <= 0 && ac_a <= 0) {
    return a;
  }
  const double ab_b = Dot(ab, p - b);
  const double ac_b = Dot(ac, p - b);
  if (ab_b >= 0 && ac_b <= ab_b) {
    return b;
  }
  const double beside_ab = ab_a * ac_b - ab_b * ac_a;
  if (beside_ab <= 0 && ab_a >= 0 && ab_b <= 0) {
    return a + ab * (ab_a / (ab_a - ab_b));
  }
  const double ab_c = Dot(ab, p - c);
  const double ac_c = Dot(ac, p - c);
  if (ac_c >= 0 && ab_c <= ac_c) {
    return c;
  }
  const double beside_ac = ab_c * ac_a - ab_a * ac_c;
  if (beside_ac <= 0 && ac_a >= 0 && ac_c <= 0) {
    return a + ac * (ac_a / (ac_a - ac_c));
  }
  const double beside_bc = ab_b * ac_c - ab_c * ac_b;
  if (beside_bc <= 0 && ac_b - ab_b >= 0 && ab_c - ac_c >= 0) {
    return b + (c - b) * ((ac_b - ab_b) / ((ac_b - ab_b) + (ab_c - ac_c)));
  }
  const double scale = 1 / (beside_bc + beside_ac + beside_ab);
  return a + ab * (beside_ac * scale) + ac * (beside_ab * scale);
}

struct NearestPlace {
  double distance = kNoLimit;
  Vec3d point;
};

// Answers how far a point is from the surface, and on which side.
class Surface {
 public:
  explicit Surface(const Mesh& mesh) : facets_(FacetsOf(mesh)), tree_(BoxesOf(mesh)) {}

  // Only right if it is nearer than `limit`.
  NearestPlace NearestTo(const Vec3d& p, double limit = kNoLimit) const {
    struct Waiting {
      double square = 0;
      std::size_t node = 0;
    };
    std::array<Waiting, 128> waiting;  // Two for each level are enough.
    std::size_t count = 0;
    waiting[count++] = {SquareTo(tree_.node(1), p), 1};
    double best = limit * limit;
    NearestPlace result;
    while (count > 0) {
      const Waiting next = waiting.at(--count);
      if (next.square > best * kMargin) {
        continue;
      }
      if (tree_.IsLeaf(next.node)) {
        for (const BoxTree::Item& item : tree_.Items(next.node)) {
          if (SquareTo(item.box, p) > best * kMargin) {
            continue;
          }
          const Vec3d there = NearestOnFacet(p, facets_[item.number]);
          const double square = Dot(p - there, p - there);
          if (square < best) {
            best = square;
            result.point = there;
          }
        }
        continue;
      }
      Waiting first{SquareTo(tree_.node(2 * next.node), p), 2 * next.node};
      Waiting later{SquareTo(tree_.node(2 * next.node + 1), p), 2 * next.node + 1};
      if (later.square < first.square) {
        std::swap(first, later);
      }
      waiting.at(count++) = later;
      waiting.at(count++) = first;
    }
    result.distance = std::sqrt(best);
    return result;
  }

  bool IsInside(const Vec3d& p) const {
    // Slanted, so that it rarely meets an edge. If it does, another one is tried.
    Vec3d direction = Normalized({0.5377, 0.1833, 0.8231});
    constexpr int kTries = 8;
    int turns = 0;
    for (int i = 0; i < kTries; ++i) {
      if (const std::optional<int> found = TurnsAlong(p, direction)) {
        turns = *found;
        break;
      }
      direction = Normalized({direction.y + 0.137, -direction.z, direction.x - 0.071});
    }
    return turns > 0;
  }

  double Area() const {
    return std::transform_reduce(
        facets_.begin(), facets_.end(), 0.0, std::plus<>(),
        [](const Facet& f) { return Length(Cross(f[1] - f[0], f[2] - f[0])) / 2; });
  }

 private:
  static std::vector<Facet> FacetsOf(const Mesh& mesh) {
    std::vector<Facet> result;
    result.reserve(mesh.triangles().size());
    for (const Triangle& t : mesh.triangles()) {
      result.push_back({ToDouble(mesh.vertices()[t[0]]), ToDouble(mesh.vertices()[t[1]]),
                        ToDouble(mesh.vertices()[t[2]])});
    }
    return result;
  }

  static std::vector<Box> BoxesOf(const Mesh& mesh) {
    std::vector<Box> result(mesh.triangles().size());
    for (std::size_t i = 0; i < result.size(); ++i) {
      for (const std::uint32_t corner : mesh.triangles()[i]) {
        result[i].Add(mesh.vertices()[corner]);
      }
    }
    return result;
  }

  static double SquareTo(const Box& box, const Vec3d& p) {
    double result = 0;
    for (std::size_t i = 0; i < 3; ++i) {
      const double gap = std::max(
          {static_cast<double>(box.minimum[i]) - At(p, i), At(p, i) - box.maximum[i], 0.0});
      result += gap * gap;
    }
    return result;
  }

  static bool Meets(const Box& box, const Vec3d& p, const Vec3d& direction) {
    double from = 0;
    double to = kNoLimit;
    for (std::size_t i = 0; i < 3; ++i) {
      const double a = (box.minimum[i] - At(p, i)) / At(direction, i);
      const double b = (box.maximum[i] - At(p, i)) / At(direction, i);
      from = std::max(from, std::min(a, b));
      to = std::min(to, std::max(a, b));
    }
    constexpr double kRounding = 1e-6;
    return from <= to + kRounding;
  }

  // How often the surface goes around the point. Nothing if the ray passes too near an edge.
  std::optional<int> TurnsAlong(const Vec3d& p, const Vec3d& direction) const {
    constexpr double kNearEdge = 1e-9;
    int turns = 0;
    std::vector<std::size_t> waiting = {1};
    while (!waiting.empty()) {
      const std::size_t node = waiting.back();
      waiting.pop_back();
      if (!Meets(tree_.node(node), p, direction)) {
        continue;
      }
      if (!tree_.IsLeaf(node)) {
        waiting.push_back(2 * node);
        waiting.push_back(2 * node + 1);
        continue;
      }
      for (const BoxTree::Item& item : tree_.Items(node)) {
        const auto& [a, b, c] = facets_[item.number];
        const Vec3d normal = Cross(b - a, c - a);
        const double size = Length(normal);
        const double slope = Dot(normal, direction);
        if (size == 0) {
          continue;
        }
        // Parts of the triangle on each side of where the ray passes.
        const double u = Dot(Cross(b - p, c - p), direction) / size;
        const double v = Dot(Cross(c - p, a - p), direction) / size;
        const double w = Dot(Cross(a - p, b - p), direction) / size;
        if (std::max({u, v, w}) > kNearEdge && std::min({u, v, w}) < -kNearEdge) {
          continue;  // Beside it.
        }
        if (std::min({std::abs(u), std::abs(v), std::abs(w)}) <= kNearEdge) {
          return std::nullopt;
        }
        if (Dot(a - p, normal) / slope > 0) {
          turns += slope > 0 ? 1 : -1;
        }
      }
    }
    return turns;
  }

  std::vector<Facet> facets_;
  BoxTree tree_;
};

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

struct Shape {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
};

// Makes the surface at one distance inside of another one. Distances are only calculated in blocks
// of the grid that it may pass through.
class Offset {
 public:
  Offset(const Surface& surface, const Bounds& bounds, double wall, double step,
         SolidProgress& progress)
      : surface_(surface), wall_(wall), step_(step), progress_(progress) {
    // Off the middle, so that points of the grid are rarely at the exact distance.
    constexpr double kShift = 0.137;
    origin_ = bounds.minimum - Vec3d{1, 1, 1} * (step * (1 + kShift));
    const Vec3d size = bounds.maximum - origin_;
    const double most = std::max({size.x, size.y, size.z}) + step;
    while (static_cast<double>(root_size_) * step < most) {
      root_size_ *= 2;
    }
  }

  Shape Make() {
    const std::vector<GridPoint> blocks = FindBlocks();
    std::vector<Piece> pieces(blocks.size());
    ForEachInParallel(
        blocks.size(), [&](std::size_t i) { pieces[i] = MakePiece(blocks[i]); }, Report(0.1, 0.6));
    Join(pieces);
    pieces = {};
    KeepInside();
    MoveToDistance();
    return Shape{std::move(vertices_), std::move(triangles_)};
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

  // Shows progress in a part of this work, and ends it if it was canceled.
  std::function<void(double)> Report(double from, double to) const {
    return [this, from, to](double part) {
      progress_.SetFraction(from + (to - from) * part);
      if (progress_.is_canceled()) {
        throw Canceled();
      }
    };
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
    const double distance = surface_.NearestTo(middle, wall_ + reach * 1.01).distance;
    if (std::abs(distance - wall_) > reach) {
      return false;
    }
    // All of it is on one side.
    return distance <= reach || surface_.IsInside(middle);
  }

  std::vector<GridPoint> FindBlocks() const {
    std::vector<GridPoint> found = {{0, 0, 0}};
    std::int64_t size = root_size_;
    while (true) {
      std::vector<std::uint8_t> is_kept(found.size());
      ForEachInParallel(
          found.size(), [&](std::size_t i) { is_kept[i] = MayPass(found[i], size) ? 1 : 0; },
          Report(0, 0.1));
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
    std::array<double, kPoints * kPoints * kPoints> depths{};  // Positive in the cavity.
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
          depths[index(x, y, z)] = before - wall_;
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
    Report(0.6, 0.65)(0);
    places_.resize(edges.size());
    triangles_.reserve(triangle_count);
    for (const Piece& piece : pieces) {
      std::vector<std::uint32_t> numbers;
      numbers.reserve(piece.edges.size());
      for (std::size_t i = 0; i < piece.edges.size(); ++i) {
        const auto at = std::ranges::lower_bound(edges, piece.edges[i]) - edges.begin();
        numbers.push_back(static_cast<std::uint32_t>(at));
        places_[static_cast<std::size_t>(at)] = piece.vertices[i];
      }
      for (const auto& [a, b, c] : piece.triangles) {
        triangles_.push_back({numbers[a], numbers[b], numbers[c]});
      }
    }
  }

  // Takes away shells that are outside of the solid, which may have borders, and cavities that are
  // too small to be of use.
  void KeepInside() {
    std::vector<std::uint32_t> shells(places_.size());
    std::iota(shells.begin(), shells.end(), 0U);
    const auto shell_of = [&](std::uint32_t vertex) {
      while (shells[vertex] != vertex) {
        shells[vertex] = shells[shells[vertex]];
        vertex = shells[vertex];
      }
      return vertex;
    };
    for (const Triangle& t : triangles_) {
      for (const std::size_t i : {1U, 2U}) {
        const std::uint32_t a = shell_of(t[0]);
        const std::uint32_t b = shell_of(t[i]);
        shells[std::max(a, b)] = std::min(a, b);
      }
    }
    std::vector<double> volumes(places_.size());
    for (const Triangle& t : triangles_) {
      volumes[shell_of(t[0])] +=
          Dot(places_[t[0]] - origin_, Cross(places_[t[1]] - origin_, places_[t[2]] - origin_)) / 6;
    }
    std::vector<std::uint8_t> is_kept(places_.size());
    ForEachInParallel(
        places_.size(),
        [&](std::size_t i) {
          const bool is_shell = shells[i] == i;
          // A negative one is around an island.
          const bool is_tiny = volumes[i] >= 0 && volumes[i] < wall_ * wall_ * wall_;
          is_kept[i] = is_shell && !is_tiny && surface_.IsInside(places_[i]) ? 1 : 0;
        },
        Report(0.65, 0.7));
    std::erase_if(triangles_, [&](const Triangle& t) { return is_kept[shell_of(t[0])] == 0; });
    constexpr std::uint32_t kGone = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> numbers(places_.size(), kGone);
    std::uint32_t next = 0;
    for (std::uint32_t i = 0; i < places_.size(); ++i) {
      if (is_kept[shell_of(i)] != 0) {
        places_[next] = places_[i];
        numbers[i] = next++;
      }
    }
    places_.resize(next);
    for (Triangle& t : triangles_) {
      t = {numbers[t[0]], numbers[t[1]], numbers[t[2]]};
    }
  }

  // Distances between points of the grid were estimated. This makes those of the vertices right.
  void MoveToDistance() {
    vertices_.resize(places_.size());
    ForEachInParallel(
        places_.size(),
        [&](std::size_t i) {
          constexpr int kRounds = 3;
          Vec3d place = places_[i];
          for (int round = 0; round < kRounds; ++round) {
            const NearestPlace nearest = surface_.NearestTo(place, wall_ + 2 * step_);
            if (nearest.distance >= wall_ + 2 * step_ || nearest.distance <= 0) {
              break;
            }
            // Not far, so that triangles don't turn over.
            const double move = std::clamp(wall_ - nearest.distance, -0.3 * step_, 0.3 * step_);
            place = place + (place - nearest.point) * (move / nearest.distance);
          }
          vertices_[i] = ToFloat(place);
        },
        Report(0.7, 0.8));
  }

  const Surface& surface_;
  double wall_;
  double step_;
  SolidProgress& progress_;
  Vec3d origin_;
  std::int64_t root_size_ = kBlock;
  std::vector<Vec3d> places_;
  std::vector<Vec3f> vertices_;
  std::vector<Triangle> triangles_;
};

MeshPtr ToMesh(std::vector<Vec3f> vertices, std::vector<Triangle> triangles) {
  auto mesh = Mesh::Create(std::move(vertices), std::move(triangles));
  return std::holds_alternative<MeshPtr>(mesh) ? std::get<MeshPtr>(std::move(mesh)) : nullptr;
}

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

// With fewer triangles, each of which is at most about `error` away.
MeshPtr Simplified(Shape shape, double error) {
  Separate(shape.vertices);
  std::vector<std::uint32_t> all;
  all.reserve(shape.triangles.size() * 3);
  for (const Triangle& t : shape.triangles) {
    all.insert(all.end(), t.begin(), t.end());
  }
  // A few places may come out with edges that have too many triangles. These are left as they were.
  constexpr int kTries = 6;
  std::vector<std::uint8_t> is_locked(shape.vertices.size());
  std::vector<std::uint32_t> corners;
  for (int i = 0; i < kTries; ++i) {
    corners = all;
    corners.resize(meshopt_simplifyWithAttributes(
        corners.data(), corners.data(), corners.size(), &shape.vertices.front().x,
        shape.vertices.size(), sizeof(Vec3f), nullptr, 0, nullptr, 0, is_locked.data(), 0,
        static_cast<float>(error), meshopt_SimplifyErrorAbsolute, nullptr));
    const std::vector<std::uint32_t> faults = FindFaults(corners);
    if (faults.empty()) {
      break;
    }
    // With what is around them.
    constexpr int kRings = 2;
    std::vector<std::uint8_t> is_near(shape.vertices.size());
    for (const std::uint32_t vertex : faults) {
      is_near[vertex] = 1;
    }
    for (int ring = 0; ring < kRings; ++ring) {
      std::vector<std::uint8_t> next = is_near;
      for (const Triangle& t : shape.triangles) {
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
  std::vector<Vec3f> vertices(shape.vertices.size());
  vertices.resize(meshopt_optimizeVertexFetch(vertices.data(), corners.data(), corners.size(),
                                              shape.vertices.data(), shape.vertices.size(),
                                              sizeof(Vec3f)));
  std::vector<Triangle> triangles;
  triangles.reserve(corners.size() / 3);
  for (std::size_t i = 0; i < corners.size(); i += 3) {
    triangles.push_back({corners[i], corners[i + 1], corners[i + 2]});
  }
  return ToMesh(std::move(vertices), std::move(triangles));
}

}  // namespace

std::variant<Cavity, CavityError> MakeCavity(const Mesh& solid, double wall_mm,
                                             SolidProgress& progress) {
  try {
    const std::optional<double> volume = SolidVolume(solid);
    if (!volume || *volume <= 0) {
      return CavityError::kNotSolid;
    }
    const Surface surface(solid);
    // Finer is slower, and coarser is less exact. Large surfaces would need too many triangles.
    constexpr double kStepsInWall = 2.5;
    constexpr double kMostStepsAcross = 700;
    const double step =
        std::max(wall_mm / kStepsInWall, std::sqrt(surface.Area()) / kMostStepsAcross);
    const Shape shape = Offset(surface, solid.bounds(), wall_mm, step, progress).Make();
    if (shape.triangles.empty()) {
      return CavityError::kNoRoom;
    }
    // The best that flat triangles can do where the inside bends around an inner corner.
    const double bend = step * step / (8 * wall_mm);
    const double error = std::max(0.01 * wall_mm, bend);
    progress.SetFraction(0.8);
    MeshPtr mesh = Simplified(shape, error);
    progress.SetFraction(0.95);
    std::optional<double> space = mesh ? SolidVolume(*mesh) : std::nullopt;
    if (!space || *space <= 0) {
      mesh = ToMesh(shape.vertices, shape.triangles);
      space = mesh ? SolidVolume(*mesh) : std::nullopt;
    }
    if (progress.is_canceled()) {
      return CavityError::kCanceled;
    }
    if (!space || *space <= 0) {
      return CavityError::kFailed;
    }
    return Cavity{std::move(mesh), *space, *volume, error + bend};
  } catch (const Canceled&) {
    return CavityError::kCanceled;
  } catch (const std::exception&) {
    return CavityError::kFailed;
  }
}

}  // namespace mulciber
