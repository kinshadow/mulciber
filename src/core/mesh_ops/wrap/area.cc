#include "core/mesh_ops/wrap/area.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <numeric>
#include <unordered_map>
#include <utility>
#include <variant>

#include "core/geometry/box_tree.h"
#include "core/geometry/bridge.h"
#include "core/geometry/crossings.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/parallel.h"
#include "core/geometry/sides.h"

namespace mulciber {
namespace {

constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();

// In steps: what is cut away at the outline, the widest gap that a band closes, the longest outline
// that is closed without one, and the least area for each length of outline.
constexpr double kSeam = 0.75;
constexpr double kWidestSeam = 5;
constexpr double kLongestAlone = 25;
constexpr double kNarrowest = 1.5;
// In squares of steps.
constexpr double kSmallTriangle = 4;
constexpr double kSmallIsland = 16;

constexpr std::size_t kSmallestPiece = 40;  // Triangles.

using Loop = std::vector<std::uint32_t>;
using Edge = std::array<std::uint32_t, 2>;

std::uint64_t KeyOf(std::uint32_t from, std::uint32_t to) {
  return std::uint64_t{from} << 32U | to;
}

Vec3d NormalOf(std::span<const Vec3f> vertices, const Triangle& t) {
  const Vec3d a = ToDouble(vertices[t[0]]);
  return Cross(ToDouble(vertices[t[1]]) - a, ToDouble(vertices[t[2]]) - a);
}

Vec3d MiddleOf(std::span<const Vec3f> vertices, const Triangle& t) {
  return (ToDouble(vertices[t[0]]) + ToDouble(vertices[t[1]]) + ToDouble(vertices[t[2]])) *
         (1.0 / 3);
}

// Puts edges behind each other. Nothing if they don't all belong to loops.
std::optional<std::vector<Loop>> LoopsOf(const std::vector<Edge>& edges) {
  std::map<std::uint32_t, std::uint32_t> next;
  for (const auto& [from, to] : edges) {
    if (!next.try_emplace(from, to).second) {
      return std::nullopt;
    }
  }
  std::vector<Loop> result;
  while (!next.empty()) {
    Loop loop;
    const std::uint32_t start = next.begin()->first;
    std::uint32_t at = start;
    do {
      const auto found = next.find(at);
      if (found == next.end()) {
        return std::nullopt;
      }
      loop.push_back(at);
      at = found->second;
      next.erase(found);
    } while (at != start);
    result.push_back(std::move(loop));
  }
  return result;
}

// The edges of triangles, sorted.
std::vector<std::uint64_t> KeysOf(std::span<const Triangle> triangles) {
  std::vector<std::uint64_t> result;
  result.reserve(triangles.size() * 3);
  for (const Triangle& t : triangles) {
    for (std::size_t k = 0; k < 3; ++k) {
      result.push_back(KeyOf(t.at(k), t.at((k + 1) % 3)));
    }
  }
  std::ranges::sort(result);
  return result;
}

// The edges of triangles that have none beside them.
std::vector<Edge> OpenEdgesOf(std::span<const Triangle> triangles) {
  const std::vector<std::uint64_t> all = KeysOf(triangles);
  std::vector<Edge> result;
  for (const std::uint64_t key : all) {
    const auto from = static_cast<std::uint32_t>(key >> 32U);
    const auto to = static_cast<std::uint32_t>(key);
    if (!std::ranges::binary_search(all, KeyOf(to, from))) {
      result.push_back({from, to});
    }
  }
  return result;
}

double LengthOf(std::span<const Vec3d> loop) {
  double result = 0;
  for (std::size_t i = 0; i < loop.size(); ++i) {
    result += Length(loop[(i + 1) % loop.size()] - loop[i]);
  }
  return result;
}

SurfaceFinder FinderOfLines(std::span<const std::array<Vec3f, 2>> lines) {
  std::vector<Vec3f> ends;
  std::vector<Triangle> flat;
  for (const auto& [from, to] : lines) {
    const auto first = static_cast<std::uint32_t>(ends.size());
    ends.push_back(from);
    ends.push_back(to);
    flat.push_back({first, first + 1, first + 1});
  }
  return {ends, flat};
}

// What is inside of a box, as corners one after the other.
std::vector<Vec3d> Clipped(std::vector<Vec3d> corners, const Vec3d& low, const Vec3d& high) {
  const auto at = [](const Vec3d& v, std::size_t axis) {
    return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
  };
  for (std::size_t side = 0; side < 6 && !corners.empty(); ++side) {
    const std::size_t axis = side / 2;
    const double sign = side % 2 == 0 ? 1 : -1;
    const double limit = at(side % 2 == 0 ? low : high, axis) * sign;
    std::vector<Vec3d> kept;
    for (std::size_t i = 0; i < corners.size(); ++i) {
      const Vec3d& from = corners[i];
      const Vec3d& to = corners[(i + 1) % corners.size()];
      const double start = at(from, axis) * sign - limit;
      const double end = at(to, axis) * sign - limit;
      if (start >= 0) {
        kept.push_back(from);
      }
      if ((start >= 0) != (end >= 0)) {
        kept.push_back(from + (to - from) * (start / (start - end)));
      }
    }
    corners = std::move(kept);
  }
  return corners;
}

[[noreturn]] void Fail() { throw OperationFailure(OperationError::Kind::kFailed); }

std::vector<Vec3d> PlacesOf(const Loop& loop, std::span<const Vec3f> vertices) {
  std::vector<Vec3d> result;
  result.reserve(loop.size());
  for (const std::uint32_t corner : loop) {
    result.push_back(ToDouble(vertices[corner]));
  }
  return result;
}

double DistanceBetween(const Vec3d& p, const Vec3d& from, const Vec3d& to) {
  const Vec3d along = to - from;
  const double square = Dot(along, along);
  const double part = square > 0 ? std::clamp(Dot(p - from, along) / square, 0.0, 1.0) : 0;
  return Length(from + along * part - p);
}

// From the corners of one to the other, on average.
double DistanceOfLoops(std::span<const Vec3d> one, std::span<const Vec3d> other) {
  constexpr std::size_t kSamples = 60;
  const std::size_t every = std::max<std::size_t>(one.size() / kSamples, 1);
  double sum = 0;
  double count = 0;
  for (std::size_t i = 0; i < one.size(); i += every) {
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < other.size(); ++k) {
      nearest = std::min(nearest, DistanceBetween(one[i], other[k], other[(k + 1) % other.size()]));
    }
    sum += nearest;
    count += 1;
  }
  return sum / count;
}

// Several loops as one. It goes to the next loop and back where they are nearest to each other, so
// that there is something on both sides of that line. `edges` are those that there are already,
// sorted by their keys. Empty if it can't be done.
Loop Merged(const std::vector<Loop>& loops, const std::vector<std::size_t>& which,
            std::span<const Vec3f> vertices, const std::vector<std::uint64_t>& edges) {
  if (which.empty()) {
    return {};
  }
  std::vector<std::size_t> left = which;
  std::ranges::sort(left, std::ranges::greater(),
                    [&loops](std::size_t i) { return loops[i].size(); });
  Loop result = loops[left.front()];
  left.erase(left.begin());
  while (!left.empty()) {
    double least = std::numeric_limits<double>::infinity();
    std::size_t next = 0;
    std::size_t at = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i < left.size(); ++i) {
      const Loop& loop = loops[left[i]];
      for (std::size_t k = 0; k < loop.size(); ++k) {
        for (std::size_t j = 0; j < result.size(); ++j) {
          const double distance =
              Length(ToDouble(vertices[loop[k]]) - ToDouble(vertices[result[j]]));
          if (distance < least && result[j] != loop[k] &&
              !std::ranges::binary_search(edges, KeyOf(result[j], loop[k])) &&
              !std::ranges::binary_search(edges, KeyOf(loop[k], result[j]))) {
            least = distance;
            next = i;
            at = j;
            start = k;
          }
        }
      }
    }
    if (!std::isfinite(least)) {
      return {};
    }
    const Loop& loop = loops[left[next]];
    Loop merged(result.begin(), result.begin() + static_cast<std::ptrdiff_t>(at) + 1);
    for (std::size_t k = 0; k <= loop.size(); ++k) {
      merged.push_back(loop[(start + k) % loop.size()]);
    }
    merged.insert(merged.end(), result.begin() + static_cast<std::ptrdiff_t>(at), result.end());
    result = std::move(merged);
    left.erase(left.begin() + static_cast<std::ptrdiff_t>(next));
  }
  return result;
}

// Adds a band whose triangles number the corners of the outline, and then those of the opening.
//
// Where a loop comes to a corner twice, two triangles can lie on each other and face opposite ways.
// These are left out, and what is beside them joins up. Or two lines of the band can have the same
// ends. Then one of them gets a corner in its middle.
void AddBand(const std::vector<Triangle>& band, const Loop& outline, const Loop& opening,
             std::vector<Vec3f>& vertices, std::vector<Triangle>& triangles) {
  const auto corner_of = [&](std::uint32_t i) {
    return i < outline.size() ? outline[i] : opening[i - outline.size()];
  };
  const auto sorted = [&](const Triangle& t) {
    Triangle result = {corner_of(t[0]), corner_of(t[1]), corner_of(t[2])};
    std::ranges::sort(result);
    return result;
  };
  std::map<Triangle, std::size_t> seen;
  std::vector<std::uint8_t> is_left_out(band.size());
  for (std::size_t i = 0; i < band.size(); ++i) {
    const auto [found, is_new] = seen.try_emplace(sorted(band[i]), i);
    if (!is_new) {
      is_left_out[i] = is_left_out[found->second] = 1;
      seen.erase(found);
    }
  }
  // Lines between both loops, by their places in these, with the number of triangles beside them.
  std::map<Edge, int> lines;
  const auto line_of = [&](const Triangle& t, std::size_t k) -> std::optional<Edge> {
    const auto [low, high] = std::minmax(t.at(k), t.at((k + 1) % 3));
    return low < outline.size() && high >= outline.size() ? std::optional<Edge>({low, high})
                                                          : std::nullopt;
  };
  for (std::size_t i = 0; i < band.size(); ++i) {
    for (std::size_t k = 0; k < 3; ++k) {
      if (const std::optional<Edge> line = line_of(band[i], k); line && is_left_out[i] == 0) {
        ++lines[*line];
      }
    }
  }
  std::map<Edge, int> by_ends;
  std::map<Edge, std::uint32_t> middles;
  for (const auto& [line, count] : lines) {
    by_ends[{corner_of(line[0]), corner_of(line[1])}] += count;
  }
  for (const auto& [line, count] : lines) {
    int& all = by_ends[{corner_of(line[0]), corner_of(line[1])}];
    if (all > 2 && count == 2) {
      all -= count;
      middles[line] = static_cast<std::uint32_t>(vertices.size());
      vertices.push_back(ToFloat(
          (ToDouble(vertices[corner_of(line[0])]) + ToDouble(vertices[corner_of(line[1])])) * 0.5));
    }
  }
  for (std::size_t i = 0; i < band.size(); ++i) {
    if (is_left_out[i] != 0) {
      continue;
    }
    std::vector<std::uint32_t> corners;
    std::size_t start = 0;  // At a new corner, so that no triangle is flat.
    for (std::size_t k = 0; k < 3; ++k) {
      corners.push_back(corner_of(band[i].at(k)));
      if (const std::optional<Edge> line = line_of(band[i], k); line && middles.contains(*line)) {
        start = corners.size();
        corners.push_back(middles.at(*line));
      }
    }
    for (std::size_t k = 1; k + 1 < corners.size(); ++k) {
      triangles.push_back({corners[start], corners[(start + k) % corners.size()],
                           corners[(start + k + 1) % corners.size()]});
    }
  }
}

// The edges that don't have exactly one triangle on each side, where the outlines are what is
// around.
std::vector<Edge> EdgesThatDoNotFit(std::span<const Triangle> triangles,
                                    const std::vector<Loop>& outlines) {
  std::vector<std::uint64_t> all = KeysOf(triangles);
  for (const Loop& loop : outlines) {
    for (std::size_t i = 0; i < loop.size(); ++i) {
      all.push_back(KeyOf(loop[i], loop[(i + 1) % loop.size()]));
    }
  }
  std::ranges::sort(all);
  std::vector<Edge> result;
  for (std::size_t i = 0; i < all.size(); ++i) {
    const auto from = static_cast<std::uint32_t>(all[i] >> 32U);
    const auto to = static_cast<std::uint32_t>(all[i]);
    if ((i > 0 && all[i] == all[i - 1]) || !std::ranges::binary_search(all, KeyOf(to, from))) {
      result.push_back({from, to});
    }
  }
  return result;
}

// Moves some vertices towards the middle of their neighbors.
void EvenOut(std::vector<Vec3f>& vertices, std::span<const Triangle> triangles,
             std::span<const std::uint8_t> is_moving) {
  struct Neighbors {
    Vec3d sum;
    double count = 0;
  };
  constexpr int kPasses = 3;
  for (int pass = 0; pass < kPasses; ++pass) {
    std::unordered_map<std::uint32_t, Neighbors> neighbors;
    for (const Triangle& t : triangles) {
      for (std::size_t k = 0; k < 3; ++k) {
        // Each edge comes once from each side, so every neighbor counts once in all.
        if (is_moving[t.at(k)] != 0) {
          Neighbors& own = neighbors[t.at(k)];
          own.sum = own.sum + ToDouble(vertices[t.at((k + 1) % 3)]);
          own.count += 1;
        }
      }
    }
    for (const auto& [vertex, own] : neighbors) {
      const Vec3d middle = own.sum * (1 / own.count);
      vertices[vertex] = ToFloat((ToDouble(vertices[vertex]) + middle) * 0.5);
    }
  }
}

// The numbers of the pieces that hang together by edges, for those that `is_in`.
template <typename IsIn>
std::vector<std::uint32_t> PiecesOf(std::span<const Side> across, const IsIn& is_in,
                                    std::uint32_t& count) {
  std::vector<std::uint32_t> result(across.size() / 3, kNone);
  std::vector<std::uint32_t> waiting;
  count = 0;
  for (std::uint32_t start = 0; start < result.size(); ++start) {
    if (result[start] != kNone || !is_in(start)) {
      continue;
    }
    result[start] = count;
    waiting = {start};
    while (!waiting.empty()) {
      const std::uint32_t triangle = waiting.back();
      waiting.pop_back();
      for (std::size_t k = 0; k < 3; ++k) {
        const Side other = across[3 * std::size_t{triangle} + k];
        if (other < kManySides && result[other / 3] == kNone && is_in(other / 3)) {
          result[other / 3] = count;
          waiting.push_back(other / 3);
        }
      }
    }
    ++count;
  }
  return result;
}

BudgetVector<Side> AcrossOf(std::span<const Triangle> triangles, std::size_t vertex_count,
                            OperationContext& context) {
  return SideTable(triangles, vertex_count, context.memory()).Across(context.memory());
}

}  // namespace

Area::Area(const Mesh& mesh, std::span<const std::uint32_t> selected, double step, double margin,
           OperationContext& context)
    : mesh_(mesh),
      step_(step),
      context_(context),
      triangles_(mesh.triangles().begin(), mesh.triangles().end()),
      across_(context.memory()),
      is_selected_(mesh.triangles().size(), 0) {
  const std::vector<std::uint32_t> numbers = NumbersForEdges(mesh, selected);
  for (Triangle& t : triangles_) {
    for (std::uint32_t& corner : t) {
      corner = numbers[corner];
    }
  }
  context_.Check();
  across_ = AcrossOf(triangles_, mesh.vertices().size(), context_);
  for (const std::uint32_t triangle : selected) {
    if (triangle < is_selected_.size()) {
      is_selected_[triangle] = 1;
    }
  }
  TidySelection();
  LeaveNarrowPieces();
  for (std::uint32_t i = 0; i < is_selected_.size(); ++i) {
    if (!IsSelected(i)) {
      rest_.push_back(i);
    }
  }
  if (rest_.size() == is_selected_.size()) {
    Fail();
  }
  FindOutlines();
  context_.Check();
  TakeSurroundings(margin);
}

// Makes the outline smoother. What is smaller than the precision goes along with the area if it is
// an island in it, a tooth of the outline, or between corners that only touch. A seam around these
// would cross itself.
void Area::TidySelection() {
  constexpr int kRounds = 10;
  for (int round = 0; round < kRounds; ++round) {
    context_.Check();
    std::vector<std::uint8_t> starts(mesh_.vertices().size(), 0);
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      for (std::size_t k = 0; k < 3; ++k) {
        const std::uint32_t corner = triangles_[i].at(k);
        if (IsSelected(i)) {
          const Side other = across_[3 * std::size_t{i} + k];
          if (other < kManySides && !IsSelected(other / 3)) {
            starts[corner] = static_cast<std::uint8_t>(std::min(starts[corner] + 1, 2));
          }
        }
      }
    }
    std::vector<std::uint32_t> taken = SmallIslands();
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      if (IsSelected(i)) {
        continue;
      }
      const Triangle& t = triangles_[i];
      const bool is_small =
          Length(NormalOf(mesh_.vertices(), t)) / 2 < kSmallTriangle * step_ * step_;
      bool is_taken = starts[t[0]] > 1 || starts[t[1]] > 1 || starts[t[2]] > 1;
      int beside = 0;
      for (std::size_t k = 0; k < 3; ++k) {
        const Side other = across_[3 * std::size_t{i} + k];
        beside += other < kManySides && IsSelected(other / 3) ? 1 : 0;
      }
      // A tooth.
      is_taken = is_taken || beside > 1;
      if (is_small && is_taken) {
        taken.push_back(i);
      }
    }
    if (taken.empty()) {
      return;
    }
    for (const std::uint32_t i : taken) {
      is_selected_[i] = 1;
    }
  }
}

// Pieces of the area that are too narrow for this precision stay as they are. Selecting a place
// often takes a few triangles of what is beside or behind it.
void Area::LeaveNarrowPieces() {
  std::uint32_t count = 0;
  const std::vector<std::uint32_t> pieces =
      PiecesOf(across_, [this](std::uint32_t i) { return IsSelected(i); }, count);
  std::vector<double> areas(count);
  std::vector<double> lengths(count);  // Of their outlines.
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (pieces[i] == kNone) {
      continue;
    }
    const Triangle& t = mesh_.triangles()[i];
    areas[pieces[i]] += Length(NormalOf(mesh_.vertices(), t)) / 2;
    for (std::size_t k = 0; k < 3; ++k) {
      const Side other = across_[3 * i + k];
      if (other < kManySides && !IsSelected(other / 3)) {
        lengths[pieces[i]] += Length(ToDouble(mesh_.vertices()[t.at((k + 1) % 3)]) -
                                     ToDouble(mesh_.vertices()[t.at(k)]));
      }
    }
  }
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (pieces[i] != kNone && areas[pieces[i]] < kNarrowest * step_ * lengths[pieces[i]]) {
      is_selected_[i] = 0;
    }
  }
}

std::vector<std::uint32_t> Area::SmallIslands() const {
  double selected = 0;
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    selected += IsSelected(i) ? Length(NormalOf(mesh_.vertices(), triangles_[i])) / 2 : 0;
  }
  constexpr double kSmallShare = 0.05;
  const double least = std::min(kSmallIsland * step_ * step_, kSmallShare * selected);
  std::vector<std::uint32_t> result;
  std::vector<std::uint8_t> is_seen(triangles_.size(), 0);
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    for (std::size_t k = 0; IsSelected(i) && k < 3; ++k) {
      const Side start = across_[3 * std::size_t{i} + k];
      if (start >= kManySides || IsSelected(start / 3) || is_seen[start / 3] != 0) {
        continue;
      }
      std::vector<std::uint32_t> island = {start / 3};
      is_seen[start / 3] = 1;
      double area = 0;
      bool is_small = true;
      for (std::size_t at = 0; at < island.size() && is_small; ++at) {
        area += Length(NormalOf(mesh_.vertices(), mesh_.triangles()[island[at]])) / 2;
        for (std::size_t side = 0; side < 3; ++side) {
          const Side other = across_[3 * std::size_t{island[at]} + side];
          if (other < kManySides && !IsSelected(other / 3)) {
            // Something large was here before.
            if (is_seen[other / 3] == 0) {
              is_seen[other / 3] = 1;
              island.push_back(other / 3);
            } else if (std::ranges::find(island, other / 3) == island.end()) {
              is_small = false;
            }
          }
        }
        constexpr std::size_t kMost = 2000;
        is_small = is_small && area < least && island.size() < kMost;
      }
      if (is_small) {
        result.insert(result.end(), island.begin(), island.end());
      }
    }
  }
  return result;
}

// Says at which triangles of the mesh it can't be done: those nearest to these places.
void Area::FailAt(std::vector<Vec3d> places) const {
  constexpr std::size_t kMost = 2000;
  const std::size_t every = std::max<std::size_t>(places.size() / kMost, 1);
  const MemoryClaim claim(context_.memory(), SurfaceFinder::EstimateBytes(triangles_.size()));
  const SurfaceFinder finder(mesh_);
  std::vector<std::uint32_t> where;
  for (std::size_t i = 0; i < places.size(); i += every) {
    where.push_back(finder.NearestTo(places[i]).facet);
  }
  std::ranges::sort(where);
  where.erase(std::ranges::unique(where).begin(), where.end());
  throw OperationFailure(OperationError::Kind::kFailed, std::move(where));
}

void Area::FindOutlines() {
  pieces_ = PiecesOf(across_, [this](std::uint32_t i) { return IsSelected(i); }, piece_count_);
  // The edges of the area, in either direction, each with one of its triangles.
  std::vector<std::pair<std::uint64_t, std::uint32_t>> area_edges;
  std::vector<Triangle> rest;
  rest.reserve(rest_.size());
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    if (!IsSelected(i)) {
      rest.push_back(triangles_[i]);
      continue;
    }
    for (std::size_t k = 0; k < 3; ++k) {
      const auto [low, high] = std::minmax(triangles_[i].at(k), triangles_[i].at((k + 1) % 3));
      area_edges.emplace_back(KeyOf(low, high), i);
    }
  }
  std::ranges::sort(area_edges);
  // An outline is where the rest would be open without the area.
  const BudgetVector<Side> across = AcrossOf(rest, mesh_.vertices().size(), context_);
  const auto beside_area = [&](Side side) -> std::uint32_t {
    if (across[side] < kManySides || across[side] == kManySides) {
      return kNone;
    }
    const auto [low, high] =
        std::minmax(rest[side / 3].at(side % 3), rest[side / 3].at((side + 1) % 3));
    const std::uint64_t key = KeyOf(low, high);
    const auto found = std::ranges::lower_bound(area_edges, std::pair(key, std::uint32_t{0}));
    return found != area_edges.end() && found->first == key ? found->second : kNone;
  };
  const auto next_of = [](Side side) { return side % 3 == 2 ? side - 2 : side + 1; };
  std::vector<std::array<Vec3f, 2>> lines;
  std::vector<std::uint8_t> is_done(across.size());
  for (Side start = 0; start < is_done.size(); ++start) {
    const std::uint32_t beside = is_done[start] == 0 ? beside_area(start) : kNone;
    if (beside == kNone) {
      continue;
    }
    Loop loop;
    Side side = start;
    do {
      is_done[side] = 1;
      const std::uint32_t from = rest[side / 3].at(side % 3);
      loop.push_back(from);
      lines.push_back(
          {mesh_.vertices()[from], mesh_.vertices()[rest[side / 3].at(next_of(side) % 3)]});
      // Around its end, through the rest. So it is clear where to go on if the outline comes to the
      // same corner twice.
      side = next_of(side);
      constexpr int kMostAround = 100'000;
      for (int i = 0; beside_area(side) == kNone; ++i) {
        side = across[side];
        if (side >= kManySides || i > kMostAround) {
          // It ends at the edge of a hole.
          FailAt({ToDouble(mesh_.vertices()[from])});
        }
        side = next_of(side);
      }
    } while (is_done[side] == 0);
    outlines_.push_back(std::move(loop));
    piece_of_outline_.push_back(pieces_[beside]);
  }
  if (!outlines_.empty()) {
    outline_finder_.emplace(FinderOfLines(lines));
  }
}

void Area::TakeSurroundings(double margin) {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  Box whole;
  std::vector<Box> boxes;
  for (std::uint32_t i = 0; i < is_selected_.size(); ++i) {
    if (!IsSelected(i)) {
      continue;
    }
    Box box;
    Triangle t{};
    for (std::size_t k = 0; k < 3; ++k) {
      const Vec3f& corner = mesh_.vertices()[mesh_.triangles()[i].at(k)];
      box.Add(corner);
      t.at(k) = static_cast<std::uint32_t>(vertices.size());
      vertices.push_back(corner);
    }
    triangles.push_back(t);
    whole.Add(box);
    boxes.push_back(box);
  }
  is_area_.assign(triangles.size(), 1);
  if (!is_separate()) {
    const BoxTree area(boxes);
    const auto wide = [margin](const Box& box) {
      const auto by = static_cast<float>(margin);
      return Box{{box.minimum[0] - by, box.minimum[1] - by, box.minimum[2] - by},
                 {box.maximum[0] + by, box.maximum[1] + by, box.maximum[2] + by}};
    };
    const Box limit = wide(whole);
    const Vec3d low{limit.minimum[0], limit.minimum[1], limit.minimum[2]};
    const Vec3d high{limit.maximum[0], limit.maximum[1], limit.maximum[2]};
    for (const std::uint32_t i : rest_) {
      Box box;
      std::vector<Vec3d> corners;
      for (const std::uint32_t corner : mesh_.triangles()[i]) {
        box.Add(mesh_.vertices()[corner]);
        corners.push_back(ToDouble(mesh_.vertices()[corner]));
      }
      bool is_near = false;
      area.ForEachMeeting(wide(box), [&is_near](std::uint32_t /*box*/) {
        is_near = true;
        return false;
      });
      if (!is_near) {
        continue;
      }
      corners = Clipped(std::move(corners), low, high);
      const auto first = static_cast<std::uint32_t>(vertices.size());
      for (const Vec3d& corner : corners) {
        vertices.push_back(ToFloat(corner));
      }
      for (std::uint32_t k = 2; k < corners.size(); ++k) {
        triangles.push_back({first, first + k - 1, first + k});
        is_area_.push_back(0);
      }
    }
  }
  auto mesh = Mesh::Create(std::move(vertices), std::move(triangles));
  if (!std::holds_alternative<MeshPtr>(mesh)) {
    Fail();
  }
  surroundings_ = std::get<MeshPtr>(std::move(mesh));
}

Skin Area::FrontOf(const Skin& skin, const SurfaceFinder& surroundings) const {
  enum class Place : std::uint8_t { kUnclear, kArea, kFront, kBack };
  std::vector<Place> places(skin.triangles.size());
  std::vector<Vec3d> nearest_places(places.size());
  ForEachInParallel(
      places.size(),
      [&](std::size_t i) {
        const Vec3d middle = MiddleOf(skin.vertices, skin.triangles[i]);
        const NearestPlace nearest = surroundings.NearestTo(middle);
        nearest_places[i] = nearest.point;
        if (is_area_[nearest.facet] != 0) {
          places[i] = Place::kArea;
          return;
        }
        const auto& [a, b, c] = surroundings.facets()[nearest.facet];
        const Vec3d normal = Cross(b - a, c - a);
        const Vec3d away = middle - nearest.point;
        const double size = Length(normal) * Length(away);
        // At the rim of an open surface, the nearest place says little about the side.
        constexpr double kStraight = 0.3;
        const double side = size > 0 ? Dot(normal, away) / size : 0;
        places[i] = side > kStraight    ? Place::kFront
                    : side < -kStraight ? Place::kBack
                                        : Place::kUnclear;
      },
      [this](double /*part*/) { context_.Check(); });
  const BudgetVector<Side> across = AcrossOf(skin.triangles, skin.vertices.size(), context_);
  // What is unclear is what it goes on to. At a sharp edge, this is right beside the area.
  std::vector<std::uint32_t> waiting;
  for (std::uint32_t i = 0; i < places.size(); ++i) {
    if (places[i] == Place::kFront || places[i] == Place::kBack) {
      waiting.push_back(i);
    }
  }
  for (std::size_t at = 0; at < waiting.size(); ++at) {
    for (std::size_t k = 0; k < 3; ++k) {
      const Side other = across[3 * std::size_t{waiting[at]} + k];
      if (other < kManySides && places[other / 3] == Place::kUnclear) {
        places[other / 3] = places[waiting[at]];
        waiting.push_back(other / 3);
      }
    }
  }
  std::uint32_t count = 0;
  const std::vector<std::uint32_t> pieces =
      PiecesOf(across, [&](std::uint32_t i) { return places[i] == Place::kArea; }, count);
  // What each piece over the area has beside it.
  std::vector<std::size_t> fronts(count);
  std::vector<std::size_t> backs(count);
  std::vector<std::uint8_t> is_alone(count, 1);
  std::vector<std::size_t> sizes(count);
  for (std::size_t i = 0; i < places.size(); ++i) {
    if (pieces[i] != kNone) {
      ++sizes[pieces[i]];
    }
    for (std::size_t k = 0; pieces[i] != kNone && k < 3; ++k) {
      const Side other = across[3 * i + k];
      if (other < kManySides && pieces[other / 3] == kNone) {
        is_alone[pieces[i]] = 0;
        fronts[pieces[i]] += places[other / 3] == Place::kFront ? 1U : 0U;
        backs[pieces[i]] += places[other / 3] == Place::kBack ? 1U : 0U;
      }
    }
  }
  std::vector<std::uint8_t> is_kept(places.size());
  bool has_any = false;
  for (std::size_t i = 0; i < places.size(); ++i) {
    if (pieces[i] == kNone) {
      continue;
    }
    // One that has nothing beside it is a shell of its own.
    const bool is_shell = is_alone[pieces[i]] != 0;
    if (!is_shell && fronts[pieces[i]] <= backs[pieces[i]]) {
      continue;
    }
    // A few may be wrong where the rest is rough. A crumb that is unclear isn't needed.
    if (backs[pieces[i]] * 20 > fronts[pieces[i]]) {
      if (sizes[pieces[i]] < kSmallestPiece) {
        continue;
      }
      std::vector<Vec3d> wrong;
      for (std::size_t side = 0; side < across.size(); ++side) {
        const Side other = across[side];
        if (pieces[side / 3] == pieces[i] && other < kManySides &&
            places[other / 3] == Place::kBack) {
          wrong.push_back(nearest_places[other / 3]);
        }
      }
      FailAt(std::move(wrong));
    }
    is_kept[i] = 1;
    has_any = true;
  }
  if (!has_any) {
    Fail();
  }
  // Where something else comes near to the area, it seems to belong to that. But what isn't the
  // area begins at an outline.
  std::uint32_t other_count = 0;
  const std::vector<std::uint32_t> others =
      PiecesOf(across, [&](std::uint32_t i) { return is_kept[i] == 0; }, other_count);
  std::vector<std::uint8_t> is_outside(other_count);
  std::vector<std::uint8_t> is_beside(other_count);
  for (std::size_t i = 0; i < places.size(); ++i) {
    constexpr double kReach = 2.5;
    if (others[i] != kNone && is_outside[others[i]] == 0 &&
        outline_finder_->FindWithin(MiddleOf(skin.vertices, skin.triangles[i]), kReach * step_,
                                    0)) {
      is_outside[others[i]] = 1;
    }
    for (std::size_t k = 0; others[i] != kNone && k < 3; ++k) {
      const Side other = across[3 * i + k];
      if (other < kManySides && others[other / 3] == kNone) {
        is_beside[others[i]] = 1;
      }
    }
  }
  for (std::size_t i = 0; i < places.size(); ++i) {
    if (others[i] != kNone && is_outside[others[i]] == 0 && is_beside[others[i]] != 0) {
      is_kept[i] = 1;
    }
  }
  // With some of what is beyond, so that its edge is nowhere near.
  constexpr int kRings = 6;
  for (int ring = 0; ring < kRings; ++ring) {
    std::vector<std::uint8_t> next = is_kept;
    for (std::size_t i = 0; i < places.size(); ++i) {
      for (std::size_t k = 0; is_kept[i] != 0 && k < 3; ++k) {
        const Side other = across[3 * i + k];
        if (other < kManySides && places[other / 3] != Place::kBack) {
          next[other / 3] = 1;
        }
      }
    }
    is_kept = std::move(next);
  }
  Skin result{skin.vertices, {}};
  for (std::size_t i = 0; i < is_kept.size(); ++i) {
    if (is_kept[i] != 0) {
      result.triangles.push_back(skin.triangles[i]);
    }
  }
  return result;
}

Skin Area::Cut(Skin skin, const SurfaceFinder& surroundings) const {
  std::vector<std::uint8_t> is_at_outline(skin.vertices.size());
  ForEachInParallel(
      skin.vertices.size(),
      [&](std::size_t i) {
        is_at_outline[i] =
            outline_finder_->FindWithin(ToDouble(skin.vertices[i]), kSeam * step_, 0) ? 1 : 0;
      },
      [this](double /*part*/) { context_.Check(); });
  std::vector<std::uint8_t> is_over(skin.triangles.size());
  ForEachInParallel(
      skin.triangles.size(),
      [&](std::size_t i) {
        const Vec3d middle = MiddleOf(skin.vertices, skin.triangles[i]);
        is_over[i] = is_area_[surroundings.NearestTo(middle).facet];
      },
      [this](double /*part*/) { context_.Check(); });
  const BudgetVector<Side> across = AcrossOf(skin.triangles, skin.vertices.size(), context_);
  std::vector<std::uint8_t> is_kept(skin.triangles.size());
  for (std::size_t i = 0; i < is_kept.size(); ++i) {
    const Triangle& t = skin.triangles[i];
    is_kept[i] =
        is_at_outline[t[0]] == 0 && is_at_outline[t[1]] == 0 && is_at_outline[t[2]] == 0 ? 1 : 0;
  }
  // The outline divides it into what is over the area and what isn't.
  std::uint32_t count = 0;
  const std::vector<std::uint32_t> pieces =
      PiecesOf(across, [&](std::uint32_t i) { return is_kept[i] != 0; }, count);
  std::vector<double> balance(count);
  std::vector<std::size_t> sizes(count);
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (pieces[i] != kNone) {
      balance[pieces[i]] += is_over[i] != 0 ? 1 : -1;
      ++sizes[pieces[i]];
    }
  }
  // Crumbs between two parts of a crooked outline only get in the way.
  const std::size_t least = count == 0 ? 0 : std::min(std::ranges::max(sizes), kSmallestPiece);
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    is_kept[i] = pieces[i] != kNone && balance[pieces[i]] > 0 && sizes[pieces[i]] >= least ? 1 : 0;
  }
  std::vector<Triangle> kept;
  std::optional<std::vector<Loop>> loops;
  // Where two openings touch at a corner, what is around it goes too.
  constexpr int kRounds = 20;
  for (int round = 0; round < kRounds && !loops; ++round) {
    kept.clear();
    for (std::size_t i = 0; i < is_kept.size(); ++i) {
      if (is_kept[i] != 0) {
        kept.push_back(skin.triangles[i]);
      }
    }
    const std::vector<Edge> open = OpenEdgesOf(kept);
    loops = LoopsOf(open);
    if (loops) {
      break;
    }
    std::vector<std::uint8_t> starts(skin.vertices.size());
    for (const Edge& edge : open) {
      starts[edge[0]] = static_cast<std::uint8_t>(std::min(starts[edge[0]] + 1, 2));
    }
    for (std::size_t i = 0; i < is_kept.size(); ++i) {
      if (std::ranges::any_of(skin.triangles[i],
                              [&](std::uint32_t corner) { return starts[corner] > 1; })) {
        is_kept[i] = 0;
      }
    }
  }
  if (!loops || kept.empty()) {
    Fail();
  }
  skin.triangles = std::move(kept);
  // The grid leaves steps at the edge, from which the band would get folds.
  constexpr int kPasses = 5;
  for (const Loop& loop : *loops) {
    std::vector<Vec3d> places = PlacesOf(loop, skin.vertices);
    for (int pass = 0; pass < kPasses; ++pass) {
      const std::vector<Vec3d> old = places;
      for (std::size_t i = 0; i < places.size(); ++i) {
        places[i] = (old[(i + places.size() - 1) % places.size()] + old[i] * 2 +
                     old[(i + 1) % places.size()]) *
                    0.25;
      }
    }
    for (std::size_t i = 0; i < places.size(); ++i) {
      skin.vertices[loop[i]] = ToFloat(surroundings.NearestTo(places[i]).point);
    }
  }
  return skin;
}

// Hidden places can be too narrow for a skin. Those that have nothing new at all stay as they are.
std::vector<std::uint8_t> Area::PiecesToGiveBack(const std::vector<Seam>& seams,
                                                 std::span<const Vec3f> vertices) const {
  std::vector<std::uint8_t> has_new(piece_count_);
  std::vector<std::uint8_t> is_open(piece_count_);
  for (const Seam& seam : seams) {
    for (const std::size_t i : seam.outlines) {
      const std::uint32_t piece = piece_of_outline_[i];
      if (!seam.openings.empty()) {
        has_new[piece] = 1;
      } else if (LengthOf(PlacesOf(outlines_[i], vertices)) > kLongestAlone * step_) {
        is_open[piece] = 1;
      }
    }
  }
  for (std::size_t i = 0; i < is_open.size(); ++i) {
    is_open[i] = is_open[i] != 0 && has_new[i] == 0 ? 1 : 0;
  }
  return is_open;
}

std::vector<std::uint64_t> Area::EdgesBetweenOutlines() const {
  std::vector<std::uint8_t> is_at_outline(mesh_.vertices().size());
  for (const Loop& loop : outlines_) {
    for (const std::uint32_t corner : loop) {
      is_at_outline[corner] = 1;
    }
  }
  std::vector<Triangle> beside;
  for (const std::uint32_t i : rest_) {
    const Triangle& t = triangles_[i];
    if (is_at_outline[t[0]] + is_at_outline[t[1]] + is_at_outline[t[2]] > 1) {
      beside.push_back(t);
    }
  }
  return KeysOf(beside);
}

// Which outlines and openings belong together. Where the area has a narrow neck, the skin comes
// apart, and one outline has several openings. Between two outlines that nearly touch, it is the
// other way round.
std::vector<Area::Seam> Area::SeamsBetween(const std::vector<Loop>& openings,
                                           std::span<const Vec3f> vertices) const {
  // First the outlines, and then the openings.
  std::vector<std::vector<Vec3d>> places;
  places.reserve(outlines_.size() + openings.size());
  for (const Loop& loop : outlines_) {
    places.push_back(PlacesOf(loop, vertices));
  }
  for (const Loop& loop : openings) {
    places.push_back(PlacesOf(loop, vertices));
  }
  std::vector<std::size_t> groups(places.size());
  std::iota(groups.begin(), groups.end(), std::size_t{0});
  for (std::size_t i = 0; i < places.size(); ++i) {
    context_.Check();
    const bool is_outline = i < outlines_.size();
    double least = kWidestSeam * step_;
    std::size_t nearest = i;
    for (std::size_t k = is_outline ? outlines_.size() : 0;
         k < (is_outline ? places.size() : outlines_.size()); ++k) {
      const double distance = DistanceOfLoops(places[i], places[k]);
      if (distance < least) {
        least = distance;
        nearest = k;
      }
    }
    const std::size_t old = groups[i];
    std::ranges::replace(groups, old, groups[nearest]);
  }
  std::map<std::size_t, Seam> seams;
  for (std::size_t i = 0; i < places.size(); ++i) {
    Seam& seam = seams[groups[i]];
    if (i < outlines_.size()) {
      seam.outlines.push_back(i);
    } else {
      seam.openings.push_back(i - outlines_.size());
    }
  }
  std::vector<Seam> result;
  result.reserve(seams.size());
  for (const auto& [group, seam] : seams) {
    result.push_back(seam);
  }
  return result;
}

// The band can cross itself or what is around it, where the outline is crooked. This evens out the
// new corners there, which start at `first`.
void Area::Untangle(std::vector<Vec3f>& vertices, std::uint32_t first,
                    const std::vector<Triangle>& added) const {
  Box whole;
  for (const Triangle& t : added) {
    for (const std::uint32_t corner : t) {
      whole.Add(vertices[corner]);
    }
  }
  std::vector<Triangle> triangles = added;
  for (const std::uint32_t i : rest_) {
    Box box;
    for (const std::uint32_t corner : triangles_[i]) {
      box.Add(vertices[corner]);
    }
    if (box.Meets(whole)) {
      triangles.push_back(triangles_[i]);
    }
  }
  std::vector<Vec3f> best;
  std::size_t fewest = std::numeric_limits<std::size_t>::max();
  constexpr int kRounds = 8;
  for (int round = 0; round <= kRounds; ++round) {
    const Mesh::CreateResult mesh = Mesh::Create(vertices, triangles);
    CrossingOptions options;
    options.should_stop = [this] { return context_.is_canceled(); };
    const MeshPtr* const created = std::get_if<MeshPtr>(&mesh);
    const std::optional<Crossings> crossings =
        created != nullptr ? FindCrossings(**created, options) : std::nullopt;
    context_.Check();
    if (!crossings) {
      break;
    }
    std::vector<std::uint8_t> is_moving(vertices.size());
    std::size_t count = 0;
    for (const std::array<std::uint32_t, 2>& pair : crossings->triangles) {
      if (pair[0] >= added.size() && pair[1] >= added.size()) {
        continue;
      }
      ++count;
      for (const std::uint32_t triangle : pair) {
        for (const std::uint32_t corner : triangles[triangle]) {
          is_moving[corner] = corner >= first ? 1 : 0;
        }
      }
    }
    if (count < fewest) {
      fewest = count;
      best.assign(vertices.begin() + first, vertices.end());
    }
    if (count == 0 || round == kRounds) {
      break;
    }
    EvenOut(vertices, added, is_moving);
  }
  std::ranges::copy(best, vertices.begin() + first);
}

Area::Joined Area::JoinedWith(const Mesh& skin) const {
  Joined result;
  result.vertices.assign(mesh_.vertices().begin(), mesh_.vertices().end());
  const auto first = static_cast<std::uint32_t>(result.vertices.size());
  result.vertices.insert(result.vertices.end(), skin.vertices().begin(), skin.vertices().end());
  std::vector<Triangle> added;
  for (const Triangle& t : skin.triangles()) {
    added.push_back({t[0] + first, t[1] + first, t[2] + first});
  }
  std::optional<std::vector<Loop>> found = LoopsOf(OpenEdgesOf(added));
  if (!found) {
    Fail();
  }

  const std::vector<Loop> openings = *std::move(found);
  const std::vector<Seam> seams = SeamsBetween(openings, result.vertices);
  const std::vector<std::uint8_t> is_given_back = PiecesToGiveBack(seams, result.vertices);
  const std::vector<std::uint64_t> outline_edges = EdgesBetweenOutlines();
  const std::vector<std::uint64_t> opening_edges = KeysOf(added);
  std::vector<Loop> joined;
  for (const Seam& seam : seams) {
    context_.Check();
    if (!seam.outlines.empty() && is_given_back[piece_of_outline_[seam.outlines.front()]] != 0) {
      continue;
    }
    for (const std::size_t i : seam.outlines) {
      joined.push_back(outlines_[i]);
    }
    const Loop outline = Merged(outlines_, seam.outlines, result.vertices, outline_edges);
    const Loop opening = Merged(openings, seam.openings, result.vertices, opening_edges);
    if (outline.empty() || opening.empty()) {
      // Bits that are smaller than a step.
      const Loop& alone = outline.empty() ? opening : outline;
      if (LengthOf(PlacesOf(alone, result.vertices)) > kLongestAlone * step_) {
        FailAt(PlacesOf(alone, result.vertices));
      }
      const auto middle = static_cast<std::uint32_t>(result.vertices.size());
      Vec3d sum;
      for (std::size_t i = 0; i < alone.size(); ++i) {
        sum = sum + ToDouble(result.vertices[alone[i]]);
        added.push_back({alone[(i + 1) % alone.size()], alone[i], middle});
      }
      result.vertices.push_back(ToFloat(sum * (1.0 / static_cast<double>(alone.size()))));
      continue;
    }
    const std::uint64_t cells = std::uint64_t{outline.size()} * opening.size();
    if (cells > kMaxBridgeCells) {
      FailAt(PlacesOf(outline, result.vertices));
    }
    const MemoryClaim claim(context_.memory(), cells * 3);
    const auto band =
        BridgeOutlines(PlacesOf(outline, result.vertices), PlacesOf(opening, result.vertices));
    context_.Check();
    if (!band) {
      FailAt(PlacesOf(outline, result.vertices));
    }
    AddBand(*band, outline, opening, result.vertices, added);
  }
  if (added.empty()) {
    Fail();
  }
  if (const std::vector<Edge> wrong = EdgesThatDoNotFit(added, joined); !wrong.empty()) {
    std::vector<Vec3d> places;
    places.reserve(wrong.size());
    for (const auto& [from, to] : wrong) {
      places.push_back((ToDouble(result.vertices[from]) + ToDouble(result.vertices[to])) * 0.5);
    }
    FailAt(std::move(places));
  }
  Untangle(result.vertices, first, added);
  for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
    if (pieces_[i] == kNone || is_given_back[pieces_[i]] != 0) {
      result.old.push_back(i);
      result.triangles.push_back(mesh_.triangles()[i]);
    }
  }
  result.triangles.insert(result.triangles.end(), added.begin(), added.end());
  return result;
}

}  // namespace mulciber
