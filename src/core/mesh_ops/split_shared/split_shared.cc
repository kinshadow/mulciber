#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include "core/geometry/sides.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

// Where more than two triangles meet at an edge, finds out which two belong together: those with
// solid between them.
class EdgeSplitter {
 public:
  // Looks at `triangles` only in Split().
  EdgeSplitter(std::span<const Vec3f> vertices, std::span<const Triangle> triangles,
               OperationContext& context)
      : vertices_(vertices),
        triangles_(triangles),
        context_(context),
        table_(triangles, vertices.size(), context.memory()),
        across_(table_.Across(context.memory())),
        patches_(context.memory()),
        areas_(context.memory()),
        is_wall_(context.memory()),
        is_crowded_(vertices.size(), 0, context.memory()) {}

  // Returns the number of edges that had too many triangles.
  std::size_t Split(bool removes_walls) {
    std::size_t count = 0;
    table_.ForEachEdge(
        [&](std::span<const SideTable::Entry> sides) { count += sides.size() > 2 ? 1U : 0U; });
    if (count > 0) {
      FindPatches();
      left_over_.assign(areas_.size(), 0);
      border_.assign(areas_.size(), 0);
      table_.ForEachEdge([&](std::span<const SideTable::Entry> sides) {
        if (sides.size() > 2) {
          is_crowded_[SideStart(triangles_, sides[0].side)] = 1;
          is_crowded_[SideEnd(triangles_, sides[0].side)] = 1;
          Pair(sides);
        } else if (sides.size() == 1) {
          border_[patches_[sides[0].side / 3]] += LengthOf(sides[0].side);
        }
      });
      if (removes_walls) {
        FindWalls();
      }
    }
    return count;
  }

  BudgetVector<Side>& across() { return across_; }
  // For each vertex, 1 if it is on an edge that had too many triangles.
  std::span<const std::uint8_t> is_crowded() const { return is_crowded_; }
  bool IsWall(std::uint32_t triangle) const {
    return !is_wall_.empty() && is_wall_[patches_[triangle]] != 0;
  }

 private:
  // The parts of the surface between the edges with too many triangles.
  void FindPatches() {
    const std::span<const Triangle> triangles = triangles_;
    patches_.assign(triangles.size(), kNone);
    BudgetVector<std::uint32_t> waiting(context_.memory());
    waiting.reserve(triangles.size());
    for (std::uint32_t first = 0; first < triangles.size(); ++first) {
      if (patches_[first] != kNone) {
        continue;
      }
      const auto number = static_cast<std::uint32_t>(areas_.size());
      double area = 0;
      patches_[first] = number;
      waiting.assign(1, first);
      while (!waiting.empty()) {
        const std::uint32_t triangle = waiting.back();
        waiting.pop_back();
        const Vec3d a = Place(triangles[triangle][0]);
        area += Length(Cross(Place(triangles[triangle][1]) - a, Place(triangles[triangle][2]) - a));
        for (Side side = triangle * 3; side < triangle * 3 + 3; ++side) {
          const Side other = across_[side];
          if (other < kManySides && patches_[other / 3] == kNone) {
            patches_[other / 3] = number;
            waiting.push_back(other / 3);
          }
        }
      }
      areas_.push_back(area);
      if (number % 1024 == 0) {
        context_.Check();
      }
    }
  }

  struct Spoke {
    double angle = 0;
    bool is_upward = false;
    Side side = 0;
  };

  void Pair(std::span<const SideTable::Entry> sides) {
    std::vector<Spoke> spokes = Spokes(sides);
    // As many must go up as down. Those of the smallest patches are left out, which are most likely
    // walls inside.
    std::ptrdiff_t balance = 0;
    for (const Spoke& spoke : spokes) {
      balance += spoke.is_upward ? 1 : -1;
    }
    while (balance != 0) {
      const bool drops_upward = balance > 0;
      auto smallest = spokes.end();
      for (auto spoke = spokes.begin(); spoke != spokes.end(); ++spoke) {
        if (spoke->is_upward == drops_upward &&
            (smallest == spokes.end() ||
             areas_[patches_[spoke->side / 3]] < areas_[patches_[smallest->side / 3]])) {
          smallest = spoke;
        }
      }
      across_[smallest->side] = kNoSide;
      left_over_[patches_[smallest->side / 3]] += LengthOf(smallest->side);
      spokes.erase(smallest);
      balance += drops_upward ? -1 : 1;
    }
    // Going around the edge from high to low angles, solid begins at an upward one and ends at the
    // next downward one. Begins where that makes sense for all, as with brackets.
    std::ptrdiff_t depth = 0;
    std::ptrdiff_t lowest = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i < spokes.size(); ++i) {
      depth += spokes[i].is_upward ? 1 : -1;
      if (depth < lowest) {
        lowest = depth;
        start = i + 1;
      }
    }
    std::vector<Side> open;
    for (std::size_t i = 0; i < spokes.size(); ++i) {
      const Spoke& spoke = spokes[(start + i) % spokes.size()];
      if (spoke.is_upward) {
        open.push_back(spoke.side);
        continue;
      }
      across_[spoke.side] = open.back();
      across_[open.back()] = spoke.side;
      open.pop_back();
    }
  }

  std::vector<Spoke> Spokes(std::span<const SideTable::Entry> sides) const {
    const std::span<const Triangle> triangles = triangles_;
    const std::uint32_t high = sides[0].other;
    const std::uint32_t low = SideStart(triangles, sides[0].side) == high
                                  ? SideEnd(triangles, sides[0].side)
                                  : SideStart(triangles, sides[0].side);
    const Vec3d axis = Normalized(Place(high) - Place(low));
    const Vec3d x =
        Normalized(std::abs(axis.x) < 0.7 ? Cross(axis, {1, 0, 0}) : Cross(axis, {0, 1, 0}));
    const Vec3d y = Cross(axis, x);
    std::vector<Spoke> result;
    for (const SideTable::Entry& entry : sides) {
      const Vec3d out = Place(SideStart(triangles, PreviousSide(entry.side))) - Place(low);
      // Rounded, so that triangles that lie on each other have the same angle.
      const double angle = std::round(std::atan2(Dot(out, y), Dot(out, x)) * 1e6) / 1e6;
      result.push_back({angle, SideStart(triangles, entry.side) == low, entry.side});
    }
    // At the same angle, one solid ends before the next begins.
    std::ranges::sort(result, [](const Spoke& a, const Spoke& b) {
      return a.angle != b.angle ? a.angle > b.angle : !a.is_upward && b.is_upward;
    });
    return result;
  }

  // Patches that mostly end where something else goes on enclose nothing.
  void FindWalls() {
    is_wall_.assign(areas_.size(), 0);
    for (std::size_t i = 0; i < areas_.size(); ++i) {
      is_wall_[i] = left_over_[i] > border_[i] ? 1 : 0;
    }
    // One that is also paired somewhere is part of a solid.
    for (Side side = 0; side < across_.size(); ++side) {
      const Side other = across_[side];
      if (other < kManySides && patches_[side / 3] != patches_[other / 3]) {
        is_wall_[patches_[side / 3]] = 0;
      }
    }
  }

  Vec3d Place(std::uint32_t vertex) const { return ToDouble(vertices_[vertex]); }
  double LengthOf(Side side) const {
    return Length(Place(SideEnd(triangles_, side)) - Place(SideStart(triangles_, side)));
  }

  std::span<const Vec3f> vertices_;
  std::span<const Triangle> triangles_;
  OperationContext& context_;
  SideTable table_;
  BudgetVector<Side> across_;
  BudgetVector<std::uint32_t> patches_;  // For each triangle.
  BudgetVector<double> areas_;           // Of the patches, times two.
  BudgetVector<std::uint8_t> is_wall_;
  BudgetVector<std::uint8_t> is_crowded_;
  std::vector<double> left_over_;  // The length of the edges where the patch wasn't paired.
  std::vector<double> border_;     // The length of its other open edges.
};

// Gives each group of triangles that are joined by edges a vertex of its own. But where holes touch
// at a corner, it stays one until they are filled. Otherwise they would become one hole.
class VertexSplitter {
 public:
  VertexSplitter(std::span<const Vec3f> vertices, std::span<Triangle> triangles,
                 std::span<const Side> across, std::span<const std::uint8_t> is_crowded,
                 OperationContext& context)
      : vertices_(vertices),
        triangles_(triangles),
        across_(across),
        is_crowded_(is_crowded),
        context_(context),
        parents_(triangles.size() * 3, 0, context.memory()) {}

  // Adds what is new at the end of `vertices`. Returns how many that are.
  std::size_t Split(BudgetVector<Vec3f>& vertices) {
    for (std::uint32_t i = 0; i < parents_.size(); ++i) {
      parents_[i] = i;
    }
    for (Side side = 0; side < across_.size(); ++side) {
      const Side other = across_[side];
      if (other >= kManySides || other < side) {
        continue;
      }
      if (side % 4096 == 0) {
        context_.Check();
      }
      // A corner has the number of the side that starts there.
      const bool is_same_way = SideStart(triangles_, side) == SideStart(triangles_, other);
      Join(side, is_same_way ? other : NextSide(other));
      Join(NextSide(side), is_same_way ? NextSide(other) : other);
    }
    BudgetVector<std::uint32_t> owners(vertices_.size(), kNone, context_.memory());
    BudgetVector<std::uint32_t> numbers(parents_.size(), kNone, context_.memory());
    // Groups at a hole keep the vertex.
    for (std::uint32_t corner = 0; corner < parents_.size(); ++corner) {
      const std::uint32_t vertex = triangles_[corner / 3][corner % 3];
      if (is_crowded_[vertex] == 0 &&
          (across_[corner] >= kManySides || across_[PreviousSide(corner)] >= kManySides)) {
        numbers[Find(corner)] = vertex;
        owners[vertex] = corner;
      }
    }
    for (std::uint32_t corner = 0; corner < parents_.size(); ++corner) {
      const std::uint32_t root = Find(corner);
      const std::uint32_t vertex = triangles_[corner / 3][corner % 3];
      if (numbers[root] == kNone) {
        if (owners[vertex] == kNone) {
          owners[vertex] = root;
          numbers[root] = vertex;
        } else {
          numbers[root] = static_cast<std::uint32_t>(vertices.size());
          vertices.push_back(vertices_[vertex]);
        }
      }
    }
    for (std::uint32_t corner = 0; corner < parents_.size(); ++corner) {
      triangles_[corner / 3][corner % 3] = numbers[Find(corner)];
    }
    return vertices.size() - vertices_.size();
  }

 private:
  std::uint32_t Find(std::uint32_t item) {
    while (parents_[item] != item) {
      parents_[item] = parents_[parents_[item]];
      item = parents_[item];
    }
    return item;
  }
  void Join(std::uint32_t a, std::uint32_t b) {
    a = Find(a);
    b = Find(b);
    parents_[std::max(a, b)] = std::min(a, b);
  }

  std::span<const Vec3f> vertices_;
  std::span<Triangle> triangles_;
  std::span<const Side> across_;
  std::span<const std::uint8_t> is_crowded_;
  OperationContext& context_;
  BudgetVector<std::uint32_t> parents_;
};

// A solid can touch itself at an edge whose two ends stay joined. Then the edge still has too many
// triangles, and two of them get a new corner in its middle.
class EdgeDivider {
 public:
  EdgeDivider(BudgetVector<Vec3f>& vertices, BudgetVector<Triangle>& triangles,
              BudgetVector<TriangleSource>& sources, BudgetVector<Side>& across,
              OperationContext& context)
      : vertices_(vertices),
        triangles_(triangles),
        sources_(sources),
        across_(across),
        context_(context) {}

  void Divide() {
    // Dividing one side of a triangle changes the numbers of its others, so there are several
    // passes. Each new corner is used only once, so this makes no new cases.
    constexpr int kMaxPasses = 16;
    for (int pass = 0; pass < kMaxPasses; ++pass) {
      context_.Check();
      BudgetVector<Side> sides(context_.memory());
      SideTable(triangles_, vertices_.size(), context_.memory())
          .ForEachEdge([&](std::span<const SideTable::Entry> on_edge) {
            if (on_edge.size() <= 2) {
              return;
            }
            // The first pair can stay.
            const Side stays = on_edge.front().side;
            for (const SideTable::Entry& entry : on_edge) {
              const Side other = across_[entry.side];
              if (entry.side != stays && other != stays &&
                  (other >= kManySides || entry.side < other)) {
                sides.push_back(entry.side);
              }
            }
          });
      if (sides.empty()) {
        return;
      }
      BudgetVector<std::uint8_t> is_done(triangles_.size(), 0, context_.memory());
      for (const Side side : sides) {
        const Side other = across_[side];
        if (is_done[side / 3] != 0 || (other < kManySides && is_done[other / 3] != 0)) {
          continue;
        }
        is_done[side / 3] = 1;
        const Vec3d start = ToDouble(vertices_[SideStart(triangles_, side)]);
        const Vec3d end = ToDouble(vertices_[SideEnd(triangles_, side)]);
        const auto middle = static_cast<std::uint32_t>(vertices_.size());
        vertices_.push_back(ToFloat((start + end) * 0.5));
        const std::uint32_t from = SideStart(triangles_, side);
        const Side second = DivideSide(side, middle);
        if (other < kManySides && other / 3 != side / 3) {
          is_done[other / 3] = 1;
          const bool is_same_way = SideStart(triangles_, other) == from;
          const Side other_second = DivideSide(other, middle);
          Link(side, is_same_way ? other : other_second);
          Link(second, is_same_way ? other_second : other);
        }
      }
    }
  }

 private:
  void Link(Side a, Side b) {
    across_[a] = b;
    if (b < kManySides) {
      across_[b] = a;
    }
  }

  // Returns the second half of the side, in a new triangle. The first one keeps its number.
  Side DivideSide(Side side, std::uint32_t middle) {
    const auto added = static_cast<std::uint32_t>(triangles_.size());
    const std::uint32_t end = SideEnd(triangles_, side);
    const std::uint32_t tip = SideStart(triangles_, PreviousSide(side));
    const Side beyond = across_[NextSide(side)];
    triangles_[side / 3][NextSide(side) % 3] = middle;
    triangles_.push_back({middle, end, tip});
    across_.insert(across_.end(), 3, kNoSide);
    sources_[side / 3].is_changed = true;
    sources_.push_back(TriangleSource(sources_[side / 3]));
    Link(added * 3 + 1, beyond);
    Link(added * 3 + 2, NextSide(side));
    return added * 3;
  }

  BudgetVector<Vec3f>& vertices_;
  BudgetVector<Triangle>& triangles_;
  BudgetVector<TriangleSource>& sources_;
  BudgetVector<Side>& across_;
  OperationContext& context_;
};

class SplitShared : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "split_shared",
                                        .version = 2,
                                        .name = "Separate shared edges",
                                        .doing = "Separating shared edges",
                                        .settings = {{.id = "remove_walls",
                                                      .name = "Remove walls inside",
                                                      .initial = 1,
                                                      .is_switch = true}},
                                        .needs_joined = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    // Vertices can become more, but not more than there are corners. Twice is a lot already.
    return SideTable::EstimateBytes(triangles, vertices) +
           triangles * (sizeof(Side) * 3 + sizeof(std::uint32_t) * 8 + sizeof(Triangle) +
                        sizeof(TriangleSource) + sizeof(std::uint32_t) + sizeof(double) * 2) +
           vertices * (sizeof(Vec3f) * 3 + sizeof(std::uint32_t)) +
           EstimateResultBytes(vertices * 2, triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& /*selection*/,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    // One that has a corner twice encloses nothing. Its two sides would seem to be shared, and
    // dividing them never ends that, so it is left out.
    BudgetVector<Triangle> triangles(context.memory());
    BudgetVector<std::uint32_t> numbers(context.memory());  // In `mesh`.
    triangles.reserve(mesh.triangles().size());
    numbers.reserve(mesh.triangles().size());
    for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
      const Triangle& t = mesh.triangles()[i];
      if (t[0] != t[1] && t[1] != t[2] && t[2] != t[0]) {
        triangles.push_back(t);
        numbers.push_back(i);
      }
    }
    EdgeSplitter edges(mesh.vertices(), triangles, context);
    const std::size_t count = edges.Split(Setting(settings, "remove_walls") != 0);
    context.ReportProgress(0.5);

    BudgetVector<Vec3f> vertices(mesh.vertices().begin(), mesh.vertices().end(), context.memory());
    const std::size_t added =
        VertexSplitter(mesh.vertices(), triangles, edges.across(), edges.is_crowded(), context)
            .Split(vertices);
    if (count == 0 && added == 0) {
      return {};
    }
    BudgetVector<TriangleSource> sources(context.memory());
    sources.reserve(triangles.size());
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      sources.push_back({i, false});
    }
    if (count > 0) {
      EdgeDivider(vertices, triangles, sources, edges.across(), context).Divide();
    }
    std::size_t kept = 0;
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      if (!edges.IsWall(sources[i].triangle)) {
        triangles[kept] = triangles[i];
        sources[kept] = sources[i];
        sources[kept++].triangle = numbers[sources[i].triangle];
      }
    }
    triangles.resize(kept);
    sources.resize(kept);
    return MakeOperationResult(vertices, triangles, sources, count, context);
  }
};

}  // namespace

const MeshOperation& SplitSharedOperation() {
  static const SplitShared operation;
  return operation;
}

}  // namespace mulciber
