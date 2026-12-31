#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "core/geometry/joined_vertices.h"
#include "core/geometry/parallel.h"
#include "core/geometry/surface_finder.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

// Makes even triangles, by doing the same few things again and again: long edges are divided, short
// ones removed, others turned so that about six triangles meet at each corner, and then the corners
// move to the middle of their neighbors, but stay on the old surface.

constexpr double kDegree = std::numbers::pi / 180;
// Edges beyond these become more even by being divided or removed.
constexpr double kLongest = 4.0 / 3;
constexpr double kShortest = 4.0 / 5;
constexpr double kNoLimit = std::numeric_limits<double>::infinity();

// Edges shorter than this part of the wanted length go first.
constexpr double kThin = 0.25;

// How even triangles are, from 0 for flat ones to 1. No step may make one worse than these.
constexpr double kThinned = 0.1;
constexpr double kGood = 0.3;
// Joining two needles may make those beside them a bit thinner. They are joined next.
constexpr double kKept = 0.6;
// Below this, any improvement counts.
constexpr double kEven = 0.5;

double AreaOf(const Mesh& mesh, std::uint32_t triangle) {
  const Triangle& t = mesh.triangles()[triangle];
  const Vec3d corner = ToDouble(mesh.vertices()[t[0]]);
  return Length(Cross(ToDouble(mesh.vertices()[t[1]]) - corner,
                      ToDouble(mesh.vertices()[t[2]]) - corner)) /
         2;
}

// Of a triangle whose sides are all this long.
double EvenArea(double length) { return std::sqrt(3.0) / 4 * length * length; }

// The one that was asked for, or else the one that keeps the number of triangles.
double LengthFor(double wanted, double area, std::size_t count) {
  if (wanted > 0) {
    return wanted;
  }
  return count == 0 ? 0 : std::sqrt(area / static_cast<double>(count) * 4 / std::sqrt(3.0));
}

class Remesher {
 public:
  Remesher(const Mesh& mesh, std::span<const std::uint32_t> selected, double length, bool is_sharp,
           OperationContext& context)
      : mesh_(mesh), length_(length), is_sharp_(is_sharp), context_(context) {
    Collect(selected);
    FindOutline();
  }

  // Nothing for more triangles than can be counted.
  static std::uint64_t EstimateBytes(double area, std::size_t count, double length) {
    const double wanted = length > 0 ? area / EvenArea(length) : 0;
    // Coarse triangles are divided before they are joined again.
    constexpr double kMore = 2;
    constexpr double kEach = 300;
    return static_cast<std::uint64_t>((static_cast<double>(count) + wanted) * kMore * kEach);
  }

  void Run() {
    Thin();
    if (is_sharp_) {
      Turn();
      FindLines();
    }
    constexpr int kRounds = 8;
    for (int round = 0; round < kRounds; ++round) {
      Split();
      Collapse();
      Turn();
      Relax();
      context_.ReportProgress(0.3 + 0.6 * (round + 1) / kRounds);
    }
    Turn();
  }

  OperationResult Finish() {
    BudgetVector<Vec3f> vertices(mesh_.vertices().begin(), mesh_.vertices().end(),
                                 context_.memory());
    // Corners that nothing has moved or divided keep their numbers.
    std::vector<std::uint32_t> numbers(corners_.size());
    for (std::size_t i = 0; i < corners_.size(); ++i) {
      if (i < old_numbers_.size()) {
        numbers[i] = old_numbers_[i];
        vertices[numbers[i]] = ToFloat(corners_[i].place);
      } else {
        numbers[i] = static_cast<std::uint32_t>(vertices.size());
        vertices.push_back(ToFloat(corners_[i].place));
      }
    }
    BudgetVector<Triangle> triangles(context_.memory());
    BudgetVector<TriangleSource> sources(context_.memory());
    std::vector<std::uint8_t> is_taken(mesh_.triangles().size(), 0);
    for (const Face& face : faces_) {
      is_taken[face.source] = 1;
    }
    for (const std::uint32_t source : flat_faces_) {
      is_taken[source] = 1;
    }
    for (std::uint32_t i = 0; i < is_taken.size(); ++i) {
      if (is_taken[i] == 0) {
        triangles.push_back(mesh_.triangles()[i]);
        sources.push_back({i, false});
      }
    }
    context_.Check();
    std::vector<Triangle> made;
    std::vector<std::uint32_t> made_from;
    for (const Face& face : faces_) {
      if (face.is_gone) {
        continue;
      }
      if (!face.is_free && !face.is_changed) {
        triangles.push_back(mesh_.triangles()[face.source]);
        sources.push_back({face.source, false});
        continue;
      }
      triangles.push_back(
          {numbers[face.corners[0]], numbers[face.corners[1]], numbers[face.corners[2]]});
      sources.push_back({face.source, true});
      if (face.is_free) {
        made.push_back(triangles.back());
        made_from.push_back(static_cast<std::uint32_t>(sources.size() - 1));
      }
    }
    if (made.empty()) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    const double moved = Compare(vertices, made, made_from, sources);
    OperationResult result =
        MakeOperationResult(vertices, triangles, sources, made.size(), context_);
    result.largest_move_mm = moved;
    return result;
  }

 private:
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

  enum class Hold : std::uint8_t {
    kFree,   // Anywhere on the surface.
    kLine,   // Only along a sharp edge.
    kFixed,  // Never.
  };

  struct Corner {
    Vec3d place;
    Hold hold = Hold::kFree;
    std::vector<std::uint32_t> faces = {};
  };

  struct Face {
    Triangle corners{};
    std::uint32_t source = 0;
    std::uint8_t lines = 0;   // One bit for each side that is a sharp edge.
    bool is_free = false;     // Selected. The others are only divided where they touch those.
    bool is_changed = false;  // Its corners are others now.
    bool is_gone = false;
  };

  struct Edge {
    double length = 0;
    std::uint32_t a = 0;
    std::uint32_t b = 0;
  };

  // Which corners count as one. Those in the same place, unless that joins surfaces which only
  // touch there. A repair takes such apart, and they must not hold each other.
  std::vector<std::uint32_t> NumbersFor(std::span<const std::uint32_t> selected) const {
    std::vector<std::uint32_t> joined = JoinVertices(mesh_.vertices());
    context_.Check();
    std::vector<std::uint32_t> own(joined.size());
    std::iota(own.begin(), own.end(), 0U);
    return own != joined && CountFaults(selected, own) < CountFaults(selected, joined) ? own
                                                                                       : joined;
  }

  // Edges that don't have two of these triangles.
  std::size_t CountFaults(std::span<const std::uint32_t> selected,
                          std::span<const std::uint32_t> numbers) const {
    std::vector<std::uint64_t> edges;
    edges.reserve(selected.size() * 3);
    for (const std::uint32_t triangle : selected) {
      const Triangle& t = mesh_.triangles()[triangle];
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

  bool IsFlat(std::uint32_t triangle, std::span<const std::uint32_t> numbers) const {
    const Triangle& t = mesh_.triangles()[triangle];
    return numbers[t[0]] == numbers[t[1]] || numbers[t[1]] == numbers[t[2]] ||
           numbers[t[2]] == numbers[t[0]];
  }

  // Takes the selected triangles, and those that share an edge with them.
  void Collect(std::span<const std::uint32_t> selected) {
    const std::vector<std::uint32_t> joined = NumbersFor(selected);
    context_.Check();
    std::vector<std::uint8_t> is_selected(mesh_.triangles().size(), 0);
    std::vector<std::uint32_t> places(mesh_.vertices().size(), kNone);
    const auto add = [&](std::uint32_t triangle, bool is_free) {
      const auto number = static_cast<std::uint32_t>(faces_.size());
      Face face{.source = triangle, .is_free = is_free};
      for (std::size_t i = 0; i < 3; ++i) {
        const std::uint32_t vertex = joined[mesh_.triangles()[triangle].at(i)];
        if (places[vertex] == kNone) {
          places[vertex] = static_cast<std::uint32_t>(corners_.size());
          corners_.push_back({.place = ToDouble(mesh_.vertices()[vertex])});
          old_numbers_.push_back(vertex);
        }
        face.corners.at(i) = places[vertex];
        corners_[places[vertex]].faces.push_back(number);
      }
      faces_.push_back(face);
    };
    for (const std::uint32_t triangle : selected) {
      if (triangle < is_selected.size() && is_selected[triangle] == 0) {
        is_selected[triangle] = 1;
        // Those with a corner twice have no surface, so they go.
        if (IsFlat(triangle, joined)) {
          flat_faces_.push_back(triangle);
        } else {
          add(triangle, true);
        }
      }
    }
    old_faces_.reserve(faces_.size());
    for (const Face& face : faces_) {
      old_faces_.push_back(face.source);
    }
    const std::size_t inside = corners_.size();
    for (std::uint32_t i = 0; i < is_selected.size(); ++i) {
      if (is_selected[i] != 0) {
        continue;
      }
      const Triangle& t = mesh_.triangles()[i];
      std::array<std::uint32_t, 3> at{};
      int shared = 0;
      for (std::size_t k = 0; k < 3; ++k) {
        at.at(k) = places[joined[t.at(k)]];
        shared += at.at(k) < inside ? 1 : 0;
      }
      if (shared == 0) {
        continue;
      }
      bool has_edge = false;
      for (std::size_t k = 0; k < 3; ++k) {
        if (at.at(k) < inside) {
          corners_[at.at(k)].hold = Hold::kFixed;
        }
        const std::uint32_t next = at.at((k + 1) % 3);
        has_edge = has_edge || (at.at(k) < inside && next < inside && at.at(k) != next &&
                                !FacesOn(at.at(k), next).empty());
      }
      if (has_edge && IsFlat(i, joined)) {
        flat_faces_.push_back(i);
      } else if (has_edge) {
        add(i, false);
      }
    }
    for (std::size_t i = inside; i < corners_.size(); ++i) {
      corners_[i].hold = Hold::kFixed;
    }
    std::vector<Triangle> triangles;
    triangles.reserve(old_faces_.size());
    for (const std::uint32_t face : old_faces_) {
      triangles.push_back(mesh_.triangles()[face]);
    }
    surface_.emplace(mesh_.vertices(), triangles);
    context_.Check();
  }

  // Whatever isn't a surface with two sides stays.
  void FindOutline() {
    for (std::uint32_t i = 0; i < old_faces_.size(); ++i) {
      for (std::size_t side = 0; side < 3; ++side) {
        const std::uint32_t a = faces_[i].corners.at(side);
        const std::uint32_t b = faces_[i].corners.at((side + 1) % 3);
        if (!IsPair(FacesOn(a, b), a, b)) {
          corners_[a].hold = Hold::kFixed;
          corners_[b].hold = Hold::kFixed;
        }
      }
    }
  }

  // Removes what is much finer than the new triangles. Otherwise each bump of a scan would have
  // sharp edges, and nothing could move.
  void Thin() {
    const double finest = kThin * length_;
    std::vector<Edge> edges = EdgesWhere([&](double length) { return length < finest; });
    if (edges.empty()) {
      return;
    }
    // Shorter ones first, so that the triangles stay even.
    const double start = std::max(edges[edges.size() / 2].length, finest / 4096);
    edges = {};
    for (double limit = std::min(start * 2, finest);; limit = std::min(limit * 2, finest)) {
      constexpr int kTimes = 3;
      for (int i = 0; i < kTimes; ++i) {
        context_.Check();
        std::size_t done = 0;
        const std::vector<Edge> found = EdgesWhere([&](double length) { return length < limit; });
        for (const Edge& edge : found) {
          const Faces beside = FacesOn(edge.a, edge.b);
          if (IsPair(beside, edge.a, edge.b) && LengthOf(edge.a, edge.b) < limit) {
            // The one that stands out more stays, which keeps edges and points.
            const bool is_first = corners_[edge.a].hold == corners_[edge.b].hold
                                      ? BendAt(edge.a) > BendAt(edge.b)
                                      : corners_[edge.a].hold > corners_[edge.b].hold;
            const std::uint32_t kept = is_first ? edge.a : edge.b;
            const std::uint32_t other = is_first ? edge.b : edge.a;
            if (CollapseEdge(other, kept, beside, corners_[kept].place, limit * 2, kThinned)) {
              ++done;
            }
          }
        }
        if (done * 10 < found.size()) {
          break;
        }
      }
      if (limit >= finest) {
        return;
      }
      context_.ReportProgress(0.3 * std::log2(limit / start) / std::log2(finest / start));
    }
  }

  Vec3d SumOfNormals(std::uint32_t corner) const {
    Vec3d sum;
    for (const std::uint32_t face : corners_[corner].faces) {
      sum = sum + NormalOf(face);
    }
    return sum;
  }

  // How far its faces look in different directions: 0 where it is flat.
  double BendAt(std::uint32_t corner) const {
    Vec3d sum;
    double all = 0;
    for (const std::uint32_t face : corners_[corner].faces) {
      const Vec3d normal = NormalOf(face);
      sum = sum + normal;
      all += Length(normal);
    }
    return all > 0 ? 1 - Length(sum) / all : 0;
  }

  void FindLines() {
    std::vector<std::array<Vec3d, 2>> lines;
    std::vector<std::vector<std::uint32_t>> along(corners_.size());
    for (std::uint32_t i = 0; i < old_faces_.size(); ++i) {
      if (faces_[i].is_gone) {
        continue;
      }
      for (std::size_t side = 0; side < 3; ++side) {
        const std::uint32_t a = faces_[i].corners.at(side);
        const std::uint32_t b = faces_[i].corners.at((side + 1) % 3);
        const Faces beside = FacesOn(a, b);
        if (!IsPair(beside, a, b)) {
          continue;
        }
        constexpr double kSharp = 35 * kDegree;
        if (AngleBetween(NormalOf(beside.numbers[0]), NormalOf(beside.numbers[1])) < kSharp) {
          continue;
        }
        faces_[i].lines |= static_cast<std::uint8_t>(1U << side);
        if (a < b) {
          along[a].push_back(b);
          along[b].push_back(a);
          lines.push_back({corners_[a].place, corners_[b].place});
        }
      }
    }
    DropShort(along);
    for (std::size_t i = 0; i < along.size(); ++i) {
      if (along[i].empty() || corners_[i].hold == Hold::kFixed) {
        continue;
      }
      // Where a line ends, meets another or has a corner of its own, nothing may move.
      constexpr double kCorner = 35 * kDegree;
      const auto way = [&](std::size_t k) {
        return corners_[along[i][k]].place - corners_[i].place;
      };
      const bool goes_on = along[i].size() == 2 && AngleBetween(way(0), way(1) * -1) < kCorner;
      corners_[i].hold = goes_on ? Hold::kLine : Hold::kFixed;
    }
    if (lines.empty()) {
      return;
    }
    std::vector<Vec3f> ends;
    std::vector<Triangle> flat;
    for (const auto& [from, to] : lines) {
      const auto first = static_cast<std::uint32_t>(ends.size());
      ends.push_back(ToFloat(from));
      ends.push_back(ToFloat(to));
      flat.push_back({first, first + 1, first + 1});
    }
    lines_.emplace(ends, flat);
  }

  // A real edge goes on for a while. Short ones are bumps, or come from triangles that are too thin
  // to say where they look.
  void DropShort(std::vector<std::vector<std::uint32_t>>& along) {
    const double least = 3 * length_;
    std::vector<std::uint8_t> is_done(along.size(), 0);
    std::vector<std::uint32_t> group;
    for (std::uint32_t start = 0; start < along.size(); ++start) {
      if (is_done[start] != 0 || along[start].empty()) {
        continue;
      }
      group = {start};
      is_done[start] = 1;
      double length = 0;
      for (std::size_t i = 0; i < group.size(); ++i) {
        const std::uint32_t corner = group[i];
        for (const std::uint32_t next : along[corner]) {
          length += LengthOf(corner, next) / 2;  // It is seen from both ends.
          if (is_done[next] == 0) {
            is_done[next] = 1;
            group.push_back(next);
          }
        }
      }
      if (length >= least) {
        continue;
      }
      for (const std::uint32_t corner : group) {
        for (const std::uint32_t number : corners_[corner].faces) {
          Face& face = faces_[number];
          for (const std::uint32_t next : along[corner]) {
            if (Has(face, next)) {
              face.lines &= static_cast<std::uint8_t>(~(1U << SideOf(face, corner, next)));
            }
          }
        }
      }
      for (const std::uint32_t corner : group) {
        along[corner].clear();
      }
    }
  }

  // The faces on an edge. More than two only matter as that.
  struct Faces {
    std::array<std::uint32_t, 2> numbers{};
    std::size_t count = 0;

    bool empty() const { return count == 0; }
  };

  static bool Has(const Face& face, std::uint32_t corner) {
    return face.corners[0] == corner || face.corners[1] == corner || face.corners[2] == corner;
  }

  static std::size_t SideFrom(const Face& face, std::uint32_t corner) {
    return face.corners[0] == corner ? 0 : face.corners[1] == corner ? 1 : 2;
  }

  // The side with these two ends, whatever its direction.
  static std::size_t SideOf(const Face& face, std::uint32_t a, std::uint32_t b) {
    const std::size_t side = SideFrom(face, a);
    return face.corners.at((side + 1) % 3) == b ? side : (side + 2) % 3;
  }

  static std::uint32_t Across(const Face& face, std::uint32_t a, std::uint32_t b) {
    return face.corners.at((SideOf(face, a, b) + 2) % 3);
  }

  static bool HasLine(const Face& face, std::size_t side) {
    return (std::uint32_t{face.lines} >> side & 1U) != 0;
  }

  static bool IsLine(const Face& face, std::uint32_t a, std::uint32_t b) {
    return HasLine(face, SideOf(face, a, b));
  }

  Faces FacesOn(std::uint32_t a, std::uint32_t b) const {
    Faces result;
    for (const std::uint32_t face : corners_[a].faces) {
      if (Has(faces_[face], b)) {
        if (result.count < 2) {
          result.numbers.at(result.count) = face;
        }
        ++result.count;
      }
    }
    return result;
  }

  // Two selected ones that face the same way.
  bool IsPair(const Faces& faces, std::uint32_t a, std::uint32_t b) const {
    if (faces.count != 2) {
      return false;
    }
    const Face& one = faces_[faces.numbers[0]];
    const Face& other = faces_[faces.numbers[1]];
    return one.is_free && other.is_free &&
           (one.corners.at(SideOf(one, a, b)) == a) != (other.corners.at(SideOf(other, a, b)) == a);
  }

  // As long as twice the area.
  Vec3d NormalAt(const Vec3d& a, const Vec3d& b, const Vec3d& c) const {
    return Cross(b - a, c - a);
  }

  Vec3d NormalOf(std::uint32_t face) const {
    const Triangle& t = faces_[face].corners;
    return NormalAt(corners_[t[0]].place, corners_[t[1]].place, corners_[t[2]].place);
  }

  static double AngleBetween(const Vec3d& a, const Vec3d& b) {
    return std::atan2(Length(Cross(a, b)), Dot(a, b));
  }

  // 1 if all sides are the same, and 0 if it is flat.
  static double QualityOf(const Vec3d& a, const Vec3d& b, const Vec3d& c) {
    const double sides = Dot(b - a, b - a) + Dot(c - b, c - b) + Dot(a - c, a - c);
    return sides > 0 ? 2 * std::sqrt(3.0) * Length(Cross(b - a, c - a)) / sides : 0;
  }

  double LengthOf(std::uint32_t a, std::uint32_t b) const {
    return Length(corners_[a].place - corners_[b].place);
  }

  // Often enough for canceling, and rarely enough to cost nothing.
  void CheckAt(std::size_t i) const {
    if (i % 65'536 == 0) {
      context_.Check();
    }
  }

  // Each edge of a selected face once.
  template <typename IsWanted>
  std::vector<Edge> EdgesWhere(const IsWanted& is_wanted) const {
    std::vector<Edge> result;
    for (std::uint32_t i = 0; i < faces_.size(); ++i) {
      CheckAt(i);
      const Face& face = faces_[i];
      if (face.is_gone || !face.is_free) {
        continue;
      }
      for (std::size_t side = 0; side < 3; ++side) {
        const std::uint32_t a = face.corners.at(side);
        const std::uint32_t b = face.corners.at((side + 1) % 3);
        const double length = LengthOf(a, b);
        if (is_wanted(length)) {
          result.push_back({length, std::min(a, b), std::max(a, b)});
        }
      }
    }
    std::ranges::sort(result, {}, [](const Edge& e) { return std::tuple(e.length, e.a, e.b); });
    const auto doubles = std::ranges::unique(
        result, [](const Edge& e, const Edge& f) { return e.a == f.a && e.b == f.b; });
    result.erase(doubles.begin(), doubles.end());
    return result;
  }

  void Split() {
    // Each time, the longest are half as long as before.
    constexpr int kMostTimes = 40;
    for (int i = 0; i < kMostTimes; ++i) {
      context_.Check();
      std::vector<Edge> edges =
          EdgesWhere([this](double length) { return length > kLongest * length_; });
      if (edges.empty()) {
        return;
      }
      // From the longest one, and those that are much shorter wait. That gives better triangles.
      const double least = edges.back().length * 0.7;
      std::ranges::reverse(edges);
      for (std::size_t k = 0; k < edges.size() && edges[k].length >= least; ++k) {
        CheckAt(k);
        SplitEdge(edges[k].a, edges[k].b);
      }
    }
  }

  void SplitEdge(std::uint32_t a, std::uint32_t b) {
    std::vector<std::uint32_t> beside;
    for (const std::uint32_t face : corners_[a].faces) {
      if (Has(faces_[face], b)) {
        beside.push_back(face);
      }
    }
    if (beside.empty()) {
      return;
    }
    const auto middle = static_cast<std::uint32_t>(corners_.size());
    const bool is_line = IsLine(faces_[beside[0]], a, b);
    const bool is_inside = IsPair(FacesOn(a, b), a, b);
    corners_.push_back({.place = (corners_[a].place + corners_[b].place) * 0.5,
                        .hold = !is_inside ? Hold::kFixed
                                : is_line  ? Hold::kLine
                                           : Hold::kFree});
    for (const std::uint32_t number : beside) {
      Face& face = faces_[number];
      const std::size_t side = SideOf(face, a, b);
      const std::uint32_t end = face.corners.at((side + 1) % 3);
      const std::uint32_t top = face.corners.at((side + 2) % 3);
      // The first half stays in this one, and loses its line from the end to the top.
      Face other = face;
      other.corners = {middle, end, top};
      other.lines = static_cast<std::uint8_t>((HasLine(face, side) ? 1U : 0U) |
                                              (HasLine(face, (side + 1) % 3) ? 2U : 0U));
      other.is_changed = true;
      face.lines = static_cast<std::uint8_t>(face.lines & ~(1U << ((side + 1) % 3)));
      face.corners.at((side + 1) % 3) = middle;
      face.is_changed = true;
      const auto added = static_cast<std::uint32_t>(faces_.size());
      std::ranges::replace(corners_[end].faces, number, added);
      corners_[top].faces.push_back(added);
      corners_[middle].faces.push_back(number);
      corners_[middle].faces.push_back(added);
      faces_.push_back(other);
    }
  }

  void Collapse() {
    context_.Check();
    for (const Edge& edge :
         EdgesWhere([this](double length) { return length < kShortest * length_; })) {
      const Faces beside = FacesOn(edge.a, edge.b);
      // Others may have changed it since.
      if (IsPair(beside, edge.a, edge.b) && LengthOf(edge.a, edge.b) < kShortest * length_) {
        Join(edge.a, edge.b, beside);
      }
    }
  }

  void Join(std::uint32_t a, std::uint32_t b, const Faces& beside) {
    // The one that is held more stays.
    if (corners_[a].hold > corners_[b].hold) {
      std::swap(a, b);
    }
    const bool is_line = IsLine(faces_[beside.numbers[0]], a, b);
    if (corners_[a].hold == Hold::kLine && !is_line) {
      return;
    }
    const bool is_free = corners_[b].hold == Hold::kFree;
    CollapseEdge(a, b, beside,
                 is_free ? (corners_[a].place + corners_[b].place) * 0.5 : corners_[b].place,
                 kLongest * length_, kGood);
  }

  // Leaves only the second one, at `target`. No edge may grow beyond `longest`.
  bool CollapseEdge(std::uint32_t a, std::uint32_t b, const Faces& beside, const Vec3d& target,
                    double longest, double least_quality) {
    if (corners_[a].hold == Hold::kFixed) {
      return false;
    }
    const std::array<std::uint32_t, 2> tops = {Across(faces_[beside.numbers[0]], a, b),
                                               Across(faces_[beside.numbers[1]], a, b)};
    if (tops[0] == tops[1] || !SharesOnly(a, b, tops) || IsTetrahedron(a, b, tops) ||
        !CanMove(a, b, target, longest, least_quality) ||
        (target != corners_[b].place && !CanMove(b, a, target, longest, least_quality))) {
      return false;
    }
    for (std::size_t i = 0; i < 2; ++i) {
      const Face& face = faces_[beside.numbers.at(i)];
      // Two sharp edges would become one.
      if (IsLine(face, a, tops.at(i)) && IsLine(face, b, tops.at(i))) {
        return false;
      }
    }
    corners_[b].place = target;
    std::array<bool, 2> has_line{};
    for (std::size_t i = 0; i < 2; ++i) {
      Face& face = faces_[beside.numbers.at(i)];
      has_line.at(i) = IsLine(face, a, tops.at(i)) || IsLine(face, b, tops.at(i));
      face.is_gone = true;
      std::erase(corners_[b].faces, beside.numbers.at(i));
      std::erase(corners_[tops.at(i)].faces, beside.numbers.at(i));
    }
    for (const std::uint32_t number : corners_[a].faces) {
      if (!faces_[number].is_gone) {
        faces_[number].corners.at(SideFrom(faces_[number], a)) = b;
        faces_[number].is_changed = true;
        corners_[b].faces.push_back(number);
      }
    }
    corners_[a].faces.clear();
    for (std::size_t i = 0; i < 2; ++i) {
      if (has_line.at(i)) {
        SetLine(b, tops.at(i));
      }
    }
    return true;
  }

  void SetLine(std::uint32_t a, std::uint32_t b) {
    for (const std::uint32_t number : corners_[a].faces) {
      if (Has(faces_[number], b)) {
        faces_[number].lines |= static_cast<std::uint8_t>(1U << SideOf(faces_[number], a, b));
      }
    }
  }

  // Whether nothing is beside both corners except for these two. Otherwise the surface would touch
  // itself afterwards.
  bool SharesOnly(std::uint32_t a, std::uint32_t b,
                  const std::array<std::uint32_t, 2>& tops) const {
    return std::ranges::all_of(corners_[a].faces, [&](std::uint32_t face) {
      return std::ranges::all_of(faces_[face].corners, [&](std::uint32_t corner) {
        return corner == a || corner == b || corner == tops[0] || corner == tops[1] ||
               FacesOn(corner, b).empty();
      });
    });
  }

  // Whether the faces that stay would lie on top of each other.
  bool IsTetrahedron(std::uint32_t a, std::uint32_t b,
                     const std::array<std::uint32_t, 2>& tops) const {
    const auto has_both = [&](std::uint32_t face) {
      return Has(faces_[face], tops[0]) && Has(faces_[face], tops[1]);
    };
    return std::ranges::any_of(corners_[a].faces, has_both) &&
           std::ranges::any_of(corners_[b].faces, has_both);
  }

  // Whether the faces of a corner stay good when it goes there. Those with `except` will be gone.
  bool CanMove(std::uint32_t corner, std::uint32_t except, const Vec3d& target, double longest,
               double least_quality) const {
    const Vec3d around = SumOfNormals(corner);
    return std::ranges::all_of(corners_[corner].faces, [&](std::uint32_t number) {
      const Face& face = faces_[number];
      if (except != kNone && Has(face, except)) {
        return true;
      }
      const std::size_t side = SideFrom(face, corner);
      const Vec3d& b = corners_[face.corners.at((side + 1) % 3)].place;
      const Vec3d& c = corners_[face.corners.at((side + 2) % 3)].place;
      const Vec3d& now = corners_[corner].place;
      // Long ones may only stay as they are.
      const auto is_too_long = [&](const Vec3d& end) {
        constexpr double kAlike = 1.02;
        const double length = Length(end - target);
        return length > longest && length > Length(end - now) * kAlike;
      };
      if (is_too_long(b) || is_too_long(c)) {
        return false;
      }
      return StaysGood({now, b, c}, {target, b, c}, around, least_quality,
                       except == kNone ? 1 : kKept);
    });
  }

  // It must not turn far, nor become much flatter than it is.
  // `around` is the direction of the surface there. One that is worse than `least_quality` must
  // keep at least the part `kept_quality` of what it had.
  static bool StaysGood(const std::array<Vec3d, 3>& before, const std::array<Vec3d, 3>& after,
                        const Vec3d& around, double least_quality, double kept_quality) {
    const double old_quality = QualityOf(before[0], before[1], before[2]);
    const double quality = QualityOf(after[0], after[1], after[2]);
    if (quality < std::min(least_quality, old_quality * kept_quality) || quality <= 0) {
      return false;
    }
    const Vec3d old_way = Cross(before[1] - before[0], before[2] - before[0]);
    const Vec3d way = Cross(after[1] - after[0], after[2] - after[0]);
    // Where it was flat, its direction says nothing. One that is crumpled may only come closer to
    // the others.
    constexpr double kFlat = 1e-3;
    constexpr double kMostTurn = 45 * kDegree;
    return old_quality < kFlat || AngleBetween(old_way, way) < kMostTurn ||
           AngleBetween(around, way) < AngleBetween(around, old_way);
  }

  // How many selected faces should meet there.
  double WantedAt(std::uint32_t corner) const {
    constexpr double kAround = 6;
    if (corners_[corner].hold != Hold::kFixed) {
      return kAround;
    }
    double angle = 0;
    for (const std::uint32_t number : corners_[corner].faces) {
      const Face& face = faces_[number];
      if (face.is_free) {
        const std::size_t side = SideFrom(face, corner);
        angle +=
            AngleBetween(corners_[face.corners.at((side + 1) % 3)].place - corners_[corner].place,
                         corners_[face.corners.at((side + 2) % 3)].place - corners_[corner].place);
      }
    }
    return std::max(1.0, std::round(angle / (60 * kDegree)));
  }

  double CountAt(std::uint32_t corner) const {
    return static_cast<double>(std::ranges::count_if(
        corners_[corner].faces, [this](std::uint32_t face) { return faces_[face].is_free; }));
  }

  void Turn() {
    context_.Check();
    const std::vector<Edge> edges = EdgesWhere([](double /*length*/) { return true; });
    for (std::size_t i = 0; i < edges.size(); ++i) {
      CheckAt(i);
      const Edge& edge = edges[i];
      const Faces beside = FacesOn(edge.a, edge.b);
      if (IsPair(beside, edge.a, edge.b)) {
        TurnEdge(beside);
      }
    }
  }

  // Joins the two corners across from an edge instead of its ends, if that is better.
  void TurnEdge(const Faces& beside) {
    Face& one = faces_[beside.numbers[0]];
    Face& other = faces_[beside.numbers[1]];
    // From a to b in the first one, and back in the other.
    std::size_t side = 0;
    while (Has(other, one.corners.at((side + 2) % 3))) {
      if (++side == 3) {
        return;
      }
    }
    const std::uint32_t a = one.corners.at(side);
    const std::uint32_t b = one.corners.at((side + 1) % 3);
    const std::uint32_t c = one.corners.at((side + 2) % 3);
    const std::uint32_t d = Across(other, a, b);
    if (IsLine(one, a, b) || c == d || !FacesOn(c, d).empty()) {
      return;
    }
    const Vec3d& at_a = corners_[a].place;
    const Vec3d& at_b = corners_[b].place;
    const Vec3d& at_c = corners_[c].place;
    const Vec3d& at_d = corners_[d].place;
    const auto off = [this](std::uint32_t corner, double change) {
      const double difference = CountAt(corner) + change - WantedAt(corner);
      return difference * difference;
    };
    const double count_before = off(a, 0) + off(b, 0) + off(c, 0) + off(d, 0);
    const double count_after = off(a, -1) + off(b, -1) + off(c, 1) + off(d, 1);
    const double quality_before =
        std::min(QualityOf(at_a, at_b, at_c), QualityOf(at_b, at_a, at_d));
    const double quality_after = std::min(QualityOf(at_a, at_d, at_c), QualityOf(at_d, at_b, at_c));
    // Flat ones first, then the counts.
    const bool is_better = quality_before < kEven || quality_after < kEven
                               ? quality_after > quality_before * 1.01
                               : count_after < count_before;
    if (!is_better) {
      return;
    }
    // The surface moves by as much as the two edges are apart.
    const Vec3d across = Cross(at_b - at_a, at_d - at_c);
    constexpr double kFar = 0.1;
    if (std::abs(Dot(across, at_c - at_a)) > kFar * length_ * Length(across)) {
      return;
    }
    // Both must look where the old ones did, or something would fold over.
    const Vec3d old_normal = NormalAt(at_a, at_b, at_c) + NormalAt(at_b, at_a, at_d);
    constexpr double kMostTurn = 35 * kDegree;
    if (AngleBetween(old_normal, NormalAt(at_a, at_d, at_c)) > kMostTurn ||
        AngleBetween(old_normal, NormalAt(at_d, at_b, at_c)) > kMostTurn) {
      return;
    }
    const auto bit = [](bool is_line, unsigned place) {
      return static_cast<std::uint8_t>(is_line ? 1U << place : 0U);
    };
    const bool line_bc = IsLine(one, b, c);
    const bool line_ca = IsLine(one, c, a);
    const bool line_ad = IsLine(other, a, d);
    const bool line_db = IsLine(other, d, b);
    one.corners = {a, d, c};
    one.lines = static_cast<std::uint8_t>(bit(line_ad, 0) | bit(line_ca, 2));
    other.corners = {d, b, c};
    other.lines = static_cast<std::uint8_t>(bit(line_db, 0) | bit(line_bc, 1));
    one.is_changed = true;
    other.is_changed = true;
    std::erase(corners_[a].faces, beside.numbers[1]);
    std::erase(corners_[b].faces, beside.numbers[0]);
    corners_[c].faces.push_back(beside.numbers[1]);
    corners_[d].faces.push_back(beside.numbers[0]);
  }

  void Relax() {
    context_.Check();
    std::vector<Vec3d> targets(corners_.size());
    ForEachInParallel(
        corners_.size(), [&](std::size_t i) { targets[i] = BetterPlace(i); },
        [this](double /*part*/) { context_.Check(); });
    for (std::uint32_t i = 0; i < corners_.size(); ++i) {
      if (corners_[i].hold != Hold::kFixed && !corners_[i].faces.empty() &&
          CanMove(i, kNone, targets[i], kNoLimit, kGood)) {
        corners_[i].place = targets[i];
      }
    }
  }

  // Between its neighbors, on the old surface.
  Vec3d BetterPlace(std::size_t number) const {
    const Corner& corner = corners_[number];
    if (corner.hold == Hold::kFixed || corner.faces.empty()) {
      return corner.place;
    }
    if (corner.hold == Hold::kLine) {
      return BetterOnLine(static_cast<std::uint32_t>(number));
    }
    Vec3d normal;
    Vec3d sum;
    double weight = 0;
    for (const std::uint32_t face : corner.faces) {
      const Vec3d across = NormalOf(face);
      const Triangle& t = faces_[face].corners;
      const double area = Length(across);
      normal = normal + across;
      sum = sum + (corners_[t[0]].place + corners_[t[1]].place + corners_[t[2]].place) * (area / 3);
      weight += area;
    }
    const double size = Length(normal);
    if (weight <= 0 || size <= 0) {
      return corner.place;
    }
    normal = normal * (1 / size);
    const Vec3d way = sum * (1 / weight) - corner.place;
    const Vec3d wanted = corner.place + way - normal * Dot(way, normal);
    const NearestPlace found = surface_->NearestTo(wanted, length_ * 2);
    // Not onto the other side of a thin wall.
    if (found.distance > length_ ||
        Dot(NormalOfFacet(surface_->facets()[found.facet]), normal) <= 0) {
      return corner.place;
    }
    return found.point;
  }

  Vec3d BetterOnLine(std::uint32_t number) const {
    const Vec3d& place = corners_[number].place;
    Vec3d sum;
    int count = 0;
    for (const std::uint32_t face : corners_[number].faces) {
      const std::size_t side = SideFrom(faces_[face], number);
      // Each neighbor is the next one in one of the two faces beside it.
      if (HasLine(faces_[face], side)) {
        sum = sum + corners_[faces_[face].corners.at((side + 1) % 3)].place;
        ++count;
      }
    }
    if (count != 2 || !lines_) {
      return place;
    }
    const NearestPlace found = lines_->NearestTo(sum * 0.5, length_ * 2);
    // Another line may be near.
    return found.distance > length_ / 2 ? place : found.point;
  }

  static Vec3d NormalOfFacet(const Facet& facet) {
    const auto& [a, b, c] = facet;
    return Cross(b - a, c - a);
  }

  // Finds the old triangle for each new one, and returns how far the surfaces are apart.
  double Compare(std::span<const Vec3f> vertices, std::span<const Triangle> made,
                 std::span<const std::uint32_t> made_from,
                 BudgetVector<TriangleSource>& sources) const {
    const SurfaceFinder now(vertices, made);
    const auto check = [this](double /*part*/) { context_.Check(); };
    std::vector<double> distances(made.size());
    ForEachInParallel(
        made.size(),
        [&](std::size_t i) {
          const auto& [a, b, c] = now.facets()[i];
          const NearestPlace found = surface_->NearestTo((a + b + c) * (1.0 / 3));
          sources[made_from[i]].triangle = old_faces_[found.facet];
          distances[i] = found.distance;
        },
        check);
    context_.ReportProgress(0.95);
    std::vector<double> others(old_numbers_.size());
    ForEachInParallel(
        others.size(),
        [&](std::size_t i) {
          // The outline is where it was, and may have others beyond it.
          if (corners_[i].hold != Hold::kFixed) {
            others[i] = now.NearestTo(ToDouble(mesh_.vertices()[old_numbers_[i]])).distance;
          }
        },
        check);
    return std::max(std::ranges::max(distances), std::ranges::max(others));
  }

  const Mesh& mesh_;
  double length_;
  bool is_sharp_;
  OperationContext& context_;
  std::vector<Corner> corners_;
  std::vector<Face> faces_;
  std::vector<std::uint32_t> old_numbers_;  // Of the first corners, in the mesh.
  std::vector<std::uint32_t> old_faces_;    // The selected ones.
  std::vector<std::uint32_t> flat_faces_;   // Those without a surface.
  std::optional<SurfaceFinder> surface_;
  std::optional<SurfaceFinder> lines_;  // Each is a triangle without an area.
};

class Remesh : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "remesh",
                                        .version = 1,
                                        .name = "Make even triangles",
                                        .doing = "Making even triangles",
                                        .settings = {{.id = "length",
                                                      .name = "Edge length (0 for as many as now)",
                                                      .initial = 0,
                                                      .minimum = 0,
                                                      .maximum = 1000,
                                                      .is_length = true},
                                                     {.id = "keeps_sharp",
                                                      .name = "Keep sharp edges",
                                                      .initial = 1,
                                                      .is_switch = true}},
                                        .settles = false};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh, const OperationSettings& settings) const override {
    double area = 0;
    for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
      area += AreaOf(mesh, i);
    }
    const std::size_t count = mesh.triangles().size();
    const double length = LengthFor(Setting(settings, "length"), area, count);
    const std::uint64_t work = Remesher::EstimateBytes(area, count, length);
    return work + work / 4 + EstimateJoining(mesh.vertices().size()) +
           SurfaceFinder::EstimateBytes(count) + EstimateResultBytes(mesh.vertices().size(), count);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    std::vector<std::uint32_t> selected = selection.triangles;
    if (selection.empty()) {
      selected.resize(mesh.triangles().size());
      for (std::uint32_t i = 0; i < selected.size(); ++i) {
        selected[i] = i;
      }
    }
    std::ranges::sort(selected);
    selected.erase(std::ranges::unique(selected).begin(), selected.end());
    std::erase_if(selected, [&mesh](std::uint32_t i) { return i >= mesh.triangles().size(); });
    double area = 0;
    for (const std::uint32_t triangle : selected) {
      area += AreaOf(mesh, triangle);
    }
    const double length = LengthFor(Setting(settings, "length"), area, selected.size());
    if (area <= 0 || length <= 0) {
      return {};
    }
    // Faces must be countable.
    constexpr double kMostTriangles = 200'000'000;
    if (area / EvenArea(length) > kMostTriangles) {
      throw OperationFailure(OperationError::Kind::kOutOfMemory);
    }
    const MemoryClaim claim(context.memory(),
                            Remesher::EstimateBytes(area, selected.size(), length));
    Remesher remesher(mesh, selected, length, Setting(settings, "keeps_sharp") != 0, context);
    remesher.Run();
    return remesher.Finish();
  }
};

}  // namespace

const MeshOperation& RemeshOperation() {
  static const Remesh operation;
  return operation;
}

}  // namespace mulciber
