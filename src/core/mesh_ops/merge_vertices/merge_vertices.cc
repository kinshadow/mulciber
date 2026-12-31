#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "core/geometry/joined_vertices.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

// Makes one corner of several that are selected, in their middle. Triangles that have two of them
// go, so what is closed stays closed.
class Merger {
 public:
  Merger(const Mesh& mesh, OperationContext& context)
      : mesh_(mesh),
        context_(context),
        joined_(mesh.vertices().size(), 0, context.memory()),
        roots_(mesh.vertices().size(), 0, context.memory()),
        chosen_(context.memory()) {
    {
      const MemoryClaim claim(context.memory(), EstimateJoining(mesh.vertices().size()));
      std::ranges::copy(JoinVertices(mesh.vertices()), joined_.begin());
    }
    std::ranges::copy(joined_, roots_.begin());
    context.Check();
  }

  static std::uint64_t EstimateBytes(std::uint64_t vertices, std::uint64_t triangles) {
    return vertices * (4 * sizeof(std::uint32_t) + sizeof(Cell) + sizeof(Vec3f) + 1 +
                       sizeof(Vec3d) + sizeof(std::uint32_t)) +
           triangles * (sizeof(Triangle) + sizeof(TriangleSource) + sizeof(Around) + 1);
  }

  void Choose(const MeshSelection& selection) {
    chosen_.reserve(mesh_.vertices().size());
    BudgetVector<std::uint8_t> is_chosen(joined_.size(), 0, context_.memory());
    const auto take = [&](std::uint32_t vertex) {
      if (vertex < joined_.size() && is_chosen[joined_[vertex]] == 0) {
        is_chosen[joined_[vertex]] = 1;
        chosen_.push_back(joined_[vertex]);
      }
    };
    for (const std::uint32_t triangle : selection.triangles) {
      if (triangle < mesh_.triangles().size()) {
        std::ranges::for_each(mesh_.triangles()[triangle], take);
      }
    }
    for (const auto& edge : selection.edges) {
      std::ranges::for_each(edge, take);
    }
    std::ranges::for_each(selection.vertices, take);
    std::ranges::sort(chosen_);
  }

  void JoinAll() {
    for (const std::uint32_t vertex : chosen_) {
      Join(chosen_.front(), vertex);
    }
  }

  // In the order of their numbers, each one that is left takes those that are this near to it. Not
  // from one to the next, or all of a fine mesh would become one.
  void JoinWithin(double distance_mm, const Vec3d& size) {
    const auto place = [&](std::uint32_t vertex) {
      const Vec3f& p = mesh_.vertices()[vertex];
      return Vec3d{p.x * size.x, p.y * size.y, p.z * size.z};
    };
    // What is near enough is in the same cell or beside it.
    const auto cell_of = [&](std::uint32_t vertex) {
      const Vec3d p = place(vertex);
      return std::array{std::floor(p.x / distance_mm), std::floor(p.y / distance_mm),
                        std::floor(p.z / distance_mm)};
    };
    BudgetVector<Cell> cells(context_.memory());
    cells.reserve(chosen_.size());
    for (const std::uint32_t vertex : chosen_) {
      cells.push_back({cell_of(vertex), vertex});
    }
    std::ranges::sort(cells);
    context_.Check();
    BudgetVector<std::uint8_t> is_taken(mesh_.vertices().size(), 0, context_.memory());
    constexpr std::size_t kStepsBetweenChecks = 1024;
    for (std::size_t i = 0; i < chosen_.size(); ++i) {
      if (i % kStepsBetweenChecks == 0) {
        context_.Check();
      }
      const std::uint32_t vertex = chosen_[i];
      if (is_taken[vertex] != 0) {
        continue;
      }
      is_taken[vertex] = 1;
      const Vec3d from = place(vertex);
      ForEachCellAround(cell_of(vertex), [&](const std::array<double, 3>& cell) {
        for (auto other = std::ranges::lower_bound(cells, cell, {}, &Cell::place);
             other != cells.end() && other->place == cell; ++other) {
          if (is_taken[other->vertex] == 0 && Length(place(other->vertex) - from) <= distance_mm) {
            is_taken[other->vertex] = 1;
            Join(vertex, other->vertex);
          }
        }
      });
    }
  }

  OperationResult Finish() {
    BudgetVector<Vec3d> middles(mesh_.vertices().size(), Vec3d(), context_.memory());
    BudgetVector<std::uint32_t> counts(mesh_.vertices().size(), 0, context_.memory());
    for (const std::uint32_t vertex : chosen_) {
      const std::uint32_t root = RootOf(vertex);
      middles[root] = middles[root] + ToDouble(mesh_.vertices()[vertex]);
      ++counts[root];
    }
    std::size_t merged = 0;
    for (const std::uint32_t vertex : chosen_) {
      merged += RootOf(vertex) != vertex ? 1U : 0U;
    }
    if (merged == 0) {
      return {};
    }
    context_.ReportProgress(0.5);
    context_.Check();

    BudgetVector<Vec3f> vertices(mesh_.vertices().begin(), mesh_.vertices().end(),
                                 context_.memory());
    double largest_move = 0;
    for (std::uint32_t i = 0; i < vertices.size(); ++i) {
      const std::uint32_t root = RootOf(joined_[i]);
      if (counts[root] > 1) {
        vertices[i] = ToFloat(middles[root] * (1.0 / counts[root]));
        largest_move =
            std::max(largest_move, Length(ToDouble(vertices[i]) - ToDouble(mesh_.vertices()[i])));
      }
    }
    BudgetVector<Triangle> triangles(context_.memory());
    BudgetVector<TriangleSource> sources(context_.memory());
    KeepTriangles(counts, triangles, sources);
    if (triangles.empty()) {
      throw OperationFailure(OperationError::Kind::kNothingLeft);
    }
    MeshSelection selected;
    for (const std::uint32_t vertex : chosen_) {
      if (RootOf(vertex) == vertex) {
        selected.vertices.push_back(vertex);
      }
    }
    OperationResult result =
        MakeOperationResult(vertices, triangles, sources, merged, context_, selected);
    result.largest_move_mm = largest_move;
    return result;
  }

 private:
  struct Cell {
    std::array<double, 3> place = {};
    std::uint32_t vertex = 0;

    friend auto operator<=>(const Cell&, const Cell&) = default;
  };
  // A triangle at a merged corner, by its corners in order.
  struct Around {
    std::array<std::uint32_t, 3> corners = {};
    bool turns = false;
    std::uint32_t triangle = 0;

    friend auto operator<=>(const Around&, const Around&) = default;
  };

  // The lowest number of those that are one now.
  std::uint32_t RootOf(std::uint32_t vertex) {
    while (roots_[vertex] != vertex) {
      roots_[vertex] = roots_[roots_[vertex]];
      vertex = roots_[vertex];
    }
    return vertex;
  }

  void Join(std::uint32_t a, std::uint32_t b) {
    a = RootOf(a);
    b = RootOf(b);
    roots_[std::max(a, b)] = std::min(a, b);
  }

  template <typename Action>
  static void ForEachCellAround(const std::array<double, 3>& place, const Action& action) {
    for (int x = -1; x <= 1; ++x) {
      for (int y = -1; y <= 1; ++y) {
        for (int z = -1; z <= 1; ++z) {
          action({place[0] + x, place[1] + y, place[2] + z});
        }
      }
    }
  }

  void KeepTriangles(std::span<const std::uint32_t> counts, BudgetVector<Triangle>& triangles,
                     BudgetVector<TriangleSource>& sources) {
    BudgetVector<std::uint8_t> goes(mesh_.triangles().size(), 0, context_.memory());
    BudgetVector<Around> around(context_.memory());
    std::size_t touching = 0;
    const auto is_merged = [&](std::uint32_t corner) {
      return counts[RootOf(joined_[corner])] > 1;
    };
    for (const Triangle& triangle : mesh_.triangles()) {
      touching += std::ranges::any_of(triangle, is_merged) ? 1U : 0U;
    }
    around.reserve(touching);
    for (std::uint32_t i = 0; i < goes.size(); ++i) {
      const Triangle& t = mesh_.triangles()[i];
      if (std::ranges::none_of(t, is_merged)) {
        continue;
      }
      std::array<std::uint32_t, 3> now = {RootOf(joined_[t[0]]), RootOf(joined_[t[1]]),
                                          RootOf(joined_[t[2]])};
      if (now[0] == now[1] || now[1] == now[2] || now[2] == now[0]) {
        goes[i] = 1;
        continue;
      }
      std::ranges::rotate(now, std::ranges::min_element(now));
      const bool turns = now[1] > now[2];
      if (turns) {
        std::swap(now[1], now[2]);
      }
      around.push_back({now, turns, i});
    }
    // Two that now lie on each other and look away from each other are a fold with nothing inside.
    std::ranges::sort(around);
    for (std::size_t begin = 0; begin < around.size();) {
      std::size_t end = begin;
      std::size_t turned = 0;
      for (; end < around.size() && around[end].corners == around[begin].corners; ++end) {
        turned += around[end].turns ? 1U : 0U;
      }
      const std::size_t pairs = std::min(turned, end - begin - turned);
      for (std::size_t i = 0; i < pairs; ++i) {
        goes[around[begin + i].triangle] = 1;
        goes[around[end - 1 - i].triangle] = 1;
      }
      begin = end;
    }
    context_.Check();
    const auto count = static_cast<std::size_t>(std::ranges::count(goes, 0));
    triangles.reserve(count);
    sources.reserve(count);
    for (std::uint32_t i = 0; i < goes.size(); ++i) {
      if (goes[i] != 0) {
        continue;
      }
      Triangle triangle = mesh_.triangles()[i];
      for (std::uint32_t& corner : triangle) {
        if (is_merged(corner)) {
          corner = RootOf(joined_[corner]);
        }
      }
      triangles.push_back(triangle);
      sources.push_back({i, false});
    }
  }

  const Mesh& mesh_;
  OperationContext& context_;
  BudgetVector<std::uint32_t> joined_;
  BudgetVector<std::uint32_t> roots_;
  BudgetVector<std::uint32_t> chosen_;  // One for each place, by its joined number.
};

class MergeVertices : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    constexpr double kMost = 1e9;
    static const OperationInfo own_info{
        .id = "merge_vertices",
        .version = 1,
        .name = "Merge Vertices",
        .doing = "Merging vertices",
        .settings = {{.id = "distance", .name = "Within", .initial = 1, .maximum = kMost},
                     {.id = "all", .name = "All into one", .is_switch = true},
                     // How many millimeters one unit along an axis of the mesh is.
                     {.id = "mm_x", .name = "mm_x", .initial = 1, .maximum = kMost},
                     {.id = "mm_y", .name = "mm_y", .initial = 1, .maximum = kMost},
                     {.id = "mm_z", .name = "mm_z", .initial = 1, .maximum = kMost}},
        .needs_selection = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t vertices = mesh.vertices().size();
    const std::uint64_t triangles = mesh.triangles().size();
    return Merger::EstimateBytes(vertices, triangles) +
           std::max(EstimateJoining(vertices), EstimateResultBytes(vertices, triangles));
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    Merger merger(mesh, context);
    merger.Choose(selection);
    context.ReportProgress(0.2);
    if (Setting(settings, "all") != 0) {
      merger.JoinAll();
    } else if (const double distance = Setting(settings, "distance"); distance > 0) {
      merger.JoinWithin(distance, {Setting(settings, "mm_x"), Setting(settings, "mm_y"),
                                   Setting(settings, "mm_z")});
    }
    return merger.Finish();
  }
};

}  // namespace

const MeshOperation& MergeVerticesOperation() {
  static const MergeVertices operation;
  return operation;
}

}  // namespace mulciber
