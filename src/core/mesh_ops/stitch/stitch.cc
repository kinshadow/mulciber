#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/sides.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

Box BoxAround(const Vec3f& point, float distance) {
  Box box;
  box.Add(Vec3f{point.x - distance, point.y - distance, point.z - distance});
  box.Add(Vec3f{point.x + distance, point.y + distance, point.z + distance});
  return box;
}

double DistanceBetween(const Vec3f& a, const Vec3f& b) { return Length(ToDouble(a) - ToDouble(b)); }

std::size_t CountOpen(std::span<const Side> across) {
  return static_cast<std::size_t>(std::ranges::count(across, kNoSide));
}

class Stitcher {
 public:
  Stitcher(const Mesh& mesh, double distance, OperationContext& context)
      : vertices_(mesh.vertices()),
        distance_(distance),
        context_(context),
        triangles_(mesh.triangles().begin(), mesh.triangles().end(), context.memory()),
        sources_(context.memory()),
        new_numbers_(mesh.vertices().size(), 0, context.memory()),
        open_vertices_(context.memory()) {
    sources_.reserve(triangles_.size());
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      sources_.push_back({i, false});
    }
    for (std::uint32_t i = 0; i < new_numbers_.size(); ++i) {
      new_numbers_[i] = i;
    }
  }

  // Only edges in this list are joined, if it isn't empty.
  OperationResult Stitch(const MeshSelection& selection) {
    std::size_t open_before = 0;
    {
      const auto across = Across();
      open_before = CountOpen(across);
      if (open_before == 0) {
        return {};
      }
      FindOpenVertices(across, selection);
    }
    context_.ReportProgress(0.3);
    const bool has_joined = JoinVertices();
    context_.ReportProgress(0.6);
    const bool has_divided = DivideEdges();
    if (!has_joined && !has_divided) {
      return {};
    }
    const std::size_t open_after = CountOpen(Across());
    context_.ReportProgress(0.9);
    if (open_after >= open_before) {
      return {};  // That didn't help, so it isn't done.
    }
    OperationResult result =
        MakeOperationResult(vertices_, triangles_, sources_, open_before - open_after, context_);
    result.largest_move_mm = largest_move_;
    return result;
  }

 private:
  BudgetVector<Side> Across() {
    return SideTable(triangles_, vertices_.size(), context_.memory()).Across(context_.memory());
  }

  void FindOpenVertices(std::span<const Side> across, const MeshSelection& selection) {
    std::vector<std::array<std::uint32_t, 2>> chosen = selection.edges;
    for (auto& edge : chosen) {
      std::ranges::sort(edge);
    }
    std::ranges::sort(chosen);
    for (Side side = 0; side < across.size(); ++side) {
      if (across[side] != kNoSide) {
        continue;
      }
      const std::uint32_t from = SideStart(triangles_, side);
      const std::uint32_t to = SideEnd(triangles_, side);
      if (chosen.empty() ||
          std::ranges::binary_search(chosen, std::array{std::min(from, to), std::max(from, to)})) {
        open_vertices_.push_back(from);
        open_vertices_.push_back(to);
      }
    }
    std::ranges::sort(open_vertices_);
    const auto rest = std::ranges::unique(open_vertices_);
    open_vertices_.erase(rest.begin(), rest.end());
  }

  std::uint32_t NumberOf(std::uint32_t vertex) const {
    while (new_numbers_[vertex] != vertex) {
      vertex = new_numbers_[vertex];
    }
    return vertex;
  }

  // Joins open vertices that are near each other, the nearest first. All that become one lie within
  // the distance of the one that stays.
  bool JoinVertices() {
    struct Pair {
      double distance = 0;
      std::uint32_t a = 0;
      std::uint32_t b = 0;
    };
    const MemoryClaim claim(context_.memory(), BoxTree::EstimateBytes(open_vertices_.size()));
    std::vector<Box> boxes;
    boxes.reserve(open_vertices_.size());
    for (const std::uint32_t vertex : open_vertices_) {
      boxes.push_back(BoxAround(vertices_[vertex], 0));
    }
    const BoxTree tree(boxes);
    BudgetVector<Pair> pairs(context_.memory());
    for (std::size_t i = 0; i < open_vertices_.size(); ++i) {
      if (i % 1024 == 0) {
        context_.Check();
      }
      const std::uint32_t vertex = open_vertices_[i];
      // At most this many, since a tolerance that is much too large would find everything.
      constexpr std::size_t kMaxNeighbors = 64;
      std::size_t found = 0;
      tree.ForEachMeeting(
          BoxAround(vertices_[vertex], static_cast<float>(distance_)), [&](std::uint32_t number) {
            const std::uint32_t other = open_vertices_[number];
            const double distance = DistanceBetween(vertices_[vertex], vertices_[other]);
            if (other > vertex && distance <= distance_ && found < kMaxNeighbors) {
              ++found;
              pairs.push_back({distance, vertex, other});
            }
          });
    }
    if (pairs.empty()) {
      return false;
    }
    std::ranges::sort(pairs, [](const Pair& x, const Pair& y) {
      return x.distance != y.distance ? x.distance < y.distance
             : x.a != y.a             ? x.a < y.a
                                      : x.b < y.b;
    });
    std::vector<std::vector<std::uint32_t>> joined;  // For each vertex that others were joined to.
    BudgetVector<std::uint32_t> places(vertices_.size(), 0, context_.memory());
    for (const Pair& pair : pairs) {
      const std::uint32_t a = std::min(NumberOf(pair.a), NumberOf(pair.b));
      const std::uint32_t b = std::max(NumberOf(pair.a), NumberOf(pair.b));
      if (a == b) {
        continue;
      }
      const auto members = [&](std::uint32_t vertex) -> std::vector<std::uint32_t>& {
        if (places[vertex] == 0) {
          joined.push_back({vertex});
          places[vertex] = static_cast<std::uint32_t>(joined.size());
        }
        return joined[places[vertex] - 1];
      };
      members(a);
      const std::vector<std::uint32_t> moved = members(b);
      if (std::ranges::any_of(moved, [&](std::uint32_t vertex) {
            return DistanceBetween(vertices_[vertex], vertices_[a]) > distance_;
          })) {
        continue;
      }
      for (const std::uint32_t vertex : moved) {
        new_numbers_[vertex] = a;
        largest_move_ = std::max(largest_move_, DistanceBetween(vertices_[vertex], vertices_[a]));
      }
      members(a).insert(members(a).end(), moved.begin(), moved.end());
    }
    for (Triangle& triangle : triangles_) {
      for (std::uint32_t& corner : triangle) {
        corner = NumberOf(corner);
      }
    }
    RemoveFlattened();
    for (std::uint32_t& vertex : open_vertices_) {
      vertex = NumberOf(vertex);
    }
    std::ranges::sort(open_vertices_);
    const auto rest = std::ranges::unique(open_vertices_);
    open_vertices_.erase(rest.begin(), rest.end());
    return true;
  }

  // Triangles with two corners that are now the same. Those beside them stay joined.
  void RemoveFlattened() {
    std::size_t kept = 0;
    for (std::size_t i = 0; i < triangles_.size(); ++i) {
      const Triangle& t = triangles_[i];
      if (t[0] != t[1] && t[1] != t[2] && t[2] != t[0]) {
        triangles_[kept] = triangles_[i];
        sources_[kept++] = sources_[i];
      }
    }
    triangles_.resize(kept);
    sources_.resize(kept);
  }

  struct Point {
    double along = 0;  // From 0 at the start of the side to 1 at its end.
    std::uint32_t vertex = 0;
  };

  // Divides open edges where the corners of others lie on them, so that both sides have the same
  // corners.
  bool DivideEdges() {
    const auto across = Across();
    // Which open vertices are joined by an open edge.
    BudgetVector<std::array<std::uint32_t, 2>> open_edges(context_.memory());
    for (Side side = 0; side < across.size(); ++side) {
      if (across[side] == kNoSide) {
        const std::uint32_t from = SideStart(triangles_, side);
        const std::uint32_t to = SideEnd(triangles_, side);
        open_edges.push_back({from, to});
        open_edges.push_back({to, from});
      }
    }
    if (open_edges.empty()) {
      return false;
    }
    std::ranges::sort(open_edges);
    const MemoryClaim claim(context_.memory(), BoxTree::EstimateBytes(open_vertices_.size()));
    std::vector<Box> boxes;
    boxes.reserve(open_vertices_.size());
    for (const std::uint32_t vertex : open_vertices_) {
      boxes.push_back(BoxAround(vertices_[vertex], 0));
    }
    const BoxTree tree(boxes);
    bool has_changed = false;
    const std::size_t count = triangles_.size();
    for (std::uint32_t triangle = 0; triangle < count; ++triangle) {
      if (triangle % 4096 == 0) {
        context_.Check();
      }
      for (Side side = triangle * 3; side < triangle * 3 + 3; ++side) {
        if (across[side] != kNoSide) {
          continue;
        }
        const std::vector<Point> points = PointsOn(side, tree, open_edges);
        if (!points.empty()) {
          Divide(side, points);
          has_changed = true;
          break;  // The other sides now belong to other triangles.
        }
      }
    }
    return has_changed;
  }

  // Corners of other open edges that go along this one, in order.
  std::vector<Point> PointsOn(Side side, const BoxTree& tree,
                              std::span<const std::array<std::uint32_t, 2>> open_edges) const {
    const std::uint32_t from = SideStart(triangles_, side);
    const std::uint32_t to = SideEnd(triangles_, side);
    const std::uint32_t across_corner = SideStart(triangles_, PreviousSide(side));
    const Vec3d start = ToDouble(vertices_[from]);
    const Vec3d along = ToDouble(vertices_[to]) - start;
    const double length = Length(along);
    std::vector<Point> points;
    if (length <= 2 * distance_) {
      return points;
    }
    Box box = BoxAround(vertices_[from], static_cast<float>(distance_));
    box.Add(BoxAround(vertices_[to], static_cast<float>(distance_)));
    tree.ForEachMeeting(box, [&](std::uint32_t number) {
      const std::uint32_t vertex = open_vertices_[number];
      if (vertex == from || vertex == to || vertex == across_corner) {
        return;
      }
      const Vec3d offset = ToDouble(vertices_[vertex]) - start;
      const double place = Dot(offset, along) / (length * length);
      if (place > 0 && place < 1 && Length(offset - along * place) <= distance_) {
        points.push_back({place, vertex});
      }
    });
    std::ranges::sort(points, [](const Point& a, const Point& b) {
      return a.along != b.along ? a.along < b.along : a.vertex < b.vertex;
    });
    // Only where another edge goes on to a neighbor on this one.
    const auto is_joined = [&](std::uint32_t a, std::uint32_t b) {
      return std::ranges::binary_search(open_edges, std::array{a, b});
    };
    std::vector<Point> result;
    for (std::size_t i = 0; i < points.size(); ++i) {
      const std::uint32_t before = i == 0 ? from : points[i - 1].vertex;
      const std::uint32_t after = i + 1 == points.size() ? to : points[i + 1].vertex;
      if (is_joined(before, points[i].vertex) || is_joined(points[i].vertex, after)) {
        result.push_back(points[i]);
      }
    }
    return result;
  }

  void Divide(Side side, std::span<const Point> points) {
    const std::uint32_t triangle = side / 3;
    const std::uint32_t to = SideEnd(triangles_, side);
    const std::uint32_t tip = SideStart(triangles_, PreviousSide(side));
    std::uint32_t last = SideStart(triangles_, side);
    const TriangleSource source{sources_[triangle].triangle, true};
    const Vec3d start = ToDouble(vertices_[last]);
    const Vec3d along = ToDouble(vertices_[to]) - start;
    bool is_first = true;
    const auto add = [&](std::uint32_t next) {
      const Triangle part = {last, next, tip};
      if (is_first) {
        triangles_[triangle] = part;
        sources_[triangle] = source;
        is_first = false;
      } else {
        triangles_.push_back(part);
        sources_.push_back(source);
      }
      last = next;
    };
    for (const Point& point : points) {
      const Vec3d on_side = start + along * point.along;
      largest_move_ = std::max(largest_move_, Length(on_side - ToDouble(vertices_[point.vertex])));
      add(point.vertex);
    }
    add(to);
  }

  std::span<const Vec3f> vertices_;
  double distance_;
  OperationContext& context_;
  BudgetVector<Triangle> triangles_;
  BudgetVector<TriangleSource> sources_;
  BudgetVector<std::uint32_t> new_numbers_;  // What each vertex was joined to, or itself.
  BudgetVector<std::uint32_t> open_vertices_;
  double largest_move_ = 0;
};

class StitchOpenEdges : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "stitch",
                                        .version = 1,
                                        .name = "Stitch open edges",
                                        .doing = "Stitching open edges",
                                        .settings = {{.id = "distance",
                                                      .name = "Largest distance",
                                                      .initial = 0.01,
                                                      .minimum = 0,
                                                      .maximum = 10,
                                                      .is_length = true}},
                                        .needs_joined = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    // Depends on how many edges are open. This is enough if a third of them are.
    return SideTable::EstimateBytes(triangles, vertices) +
           triangles * (sizeof(Triangle) * 2 + sizeof(TriangleSource) * 2 + sizeof(Side) * 3) +
           vertices * (sizeof(std::uint32_t) * 2 + sizeof(BoxTree::Item) * 4) +
           EstimateResultBytes(vertices, triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    return Stitcher(mesh, Setting(settings, "distance"), context).Stitch(selection);
  }
};

}  // namespace

const MeshOperation& StitchOperation() {
  static const StitchOpenEdges operation;
  return operation;
}

}  // namespace mulciber
