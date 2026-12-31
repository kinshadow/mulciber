#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <string_view>
#include <vector>

#include "core/geometry/joined_vertices.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

// The new place of a corner, by the rows of a matrix. Each row is made from x, y, z and 1.
constexpr std::array<std::array<std::string_view, 4>, 3> kMatrix = {
    {{"x_from_x", "x_from_y", "x_from_z", "move_x"},
     {"y_from_x", "y_from_y", "y_from_z", "move_y"},
     {"z_from_x", "z_from_y", "z_from_z", "move_z"}}};
// How many millimeters one unit along an axis of the mesh is.
constexpr std::array<std::string_view, 3> kSizes = {"mm_x", "mm_y", "mm_z"};

// How much each corner goes along, from 0 to 1. Corners in the same place count as one, so that
// nothing comes apart there.
class Weights {
 public:
  Weights(const Mesh& mesh, const MeshSelection& selection, OperationContext& context)
      : mesh_(mesh),
        context_(context),
        joined_(mesh.vertices().size(), 0, context.memory()),
        weights_(mesh.vertices().size(), 0, context.memory()) {
    {
      const MemoryClaim claim(context.memory(), EstimateJoining(mesh.vertices().size()));
      std::ranges::copy(JoinVertices(mesh.vertices()), joined_.begin());
    }
    context.Check();
    const auto take = [this](std::uint32_t vertex) {
      if (vertex < joined_.size() && weights_[joined_[vertex]] == 0) {
        weights_[joined_[vertex]] = 1;
        ++count_;
      }
    };
    for (const std::uint32_t triangle : selection.triangles) {
      if (triangle < mesh.triangles().size()) {
        std::ranges::for_each(mesh.triangles()[triangle], take);
      }
    }
    for (const auto& edge : selection.edges) {
      std::ranges::for_each(edge, take);
    }
    std::ranges::for_each(selection.vertices, take);
  }

  static std::uint64_t EstimateBytes(std::uint64_t vertices, std::uint64_t triangles) {
    // The queue doubles while it grows, and holds a corner once for each neighbor at most.
    return vertices * (sizeof(std::uint32_t) + sizeof(float)) +
           std::max(EstimateJoining(vertices),
                    vertices * (sizeof(std::size_t) + sizeof(std::uint32_t)) +
                        triangles * 6 * (sizeof(std::uint32_t) + 3 * sizeof(Waiting)) + 1000);
  }

  // Lets those around the selection follow, less and less up to this distance. Only what hangs
  // together with it that near, so that the other side of a thin wall stays.
  void Spread(double reach_mm, const Vec3d& size) {
    if (count_ == 0) {
      return;
    }
    const std::size_t vertex_count = joined_.size();
    BudgetVector<std::size_t> starts(vertex_count + 1, 0, context_.memory());
    for (const Triangle& triangle : mesh_.triangles()) {
      for (const std::uint32_t corner : triangle) {
        starts[joined_[corner] + 1] += 2;
      }
    }
    for (std::size_t i = 0; i < vertex_count; ++i) {
      starts[i + 1] += starts[i];
    }
    BudgetVector<std::uint32_t> neighbors(starts.back(), 0, context_.memory());
    for (const Triangle& triangle : mesh_.triangles()) {
      for (std::size_t i = 0; i < 3; ++i) {
        const std::uint32_t corner = joined_[triangle.at(i)];
        neighbors[starts[corner]++] = joined_[triangle.at((i + 1) % 3)];
        neighbors[starts[corner]++] = joined_[triangle.at((i + 2) % 3)];
      }
    }
    for (std::size_t i = vertex_count; i > 0; --i) {
      starts[i] = starts[i - 1];
    }
    starts[0] = 0;
    context_.Check();

    const auto place = [&](std::uint32_t vertex) {
      const Vec3f& p = mesh_.vertices()[vertex];
      return Vec3d{p.x * size.x, p.y * size.y, p.z * size.z};
    };
    // The distance to the nearest selected corner, as far as it is known.
    BudgetVector<std::uint32_t> nearest(vertex_count, kNone, context_.memory());
    std::priority_queue<Waiting, BudgetVector<Waiting>, std::greater<>> queue(
        std::greater<>(), BudgetVector<Waiting>(context_.memory()));
    for (std::uint32_t i = 0; i < vertex_count; ++i) {
      if (weights_[i] == 1) {
        nearest[i] = i;
        queue.push({0, i, i});
      }
    }
    constexpr std::size_t kStepsBetweenChecks = 4096;
    for (std::size_t step = 1; !queue.empty(); ++step) {
      if (step % kStepsBetweenChecks == 0) {
        context_.Check();
      }
      const Waiting now = queue.top();
      queue.pop();
      if (nearest[now.vertex] != now.source) {
        continue;
      }
      const Vec3d source = place(now.source);
      for (std::size_t i = starts[now.vertex]; i < starts[now.vertex + 1]; ++i) {
        const std::uint32_t other = neighbors[i];
        const double distance = Length(place(other) - source);
        if (distance < reach_mm &&
            (nearest[other] == kNone || distance < Length(place(other) - place(nearest[other])))) {
          nearest[other] = now.source;
          weights_[other] = static_cast<float>(ShareAt(distance / reach_mm));
          queue.push({distance, other, now.source});
        }
      }
    }
  }

  std::size_t count() const { return count_; }  // Of the places that were selected.
  double Of(std::size_t vertex) const { return weights_[joined_[vertex]]; }

 private:
  struct Waiting {
    double distance = 0;
    std::uint32_t vertex = 0;
    std::uint32_t source = 0;

    friend auto operator<=>(const Waiting&, const Waiting&) = default;
  };
  static constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();

  // Flat at both ends, so that no edge appears there.
  static double ShareAt(double part) {
    const double rest = 1 - part * part;
    return rest * rest;
  }

  const Mesh& mesh_;
  OperationContext& context_;
  BudgetVector<std::uint32_t> joined_;
  BudgetVector<float> weights_;  // By the joined number.
  std::size_t count_ = 0;
};

// Moves, turns or scales the corners of what is selected.
class MoveVertices : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info = [] {
      constexpr double kMost = 1e9;
      OperationInfo result{.id = "move_vertices",
                           .version = 1,
                           .name = "Move Vertices",
                           .doing = "Moving vertices",
                           .settings = {},
                           .settles = false,
                           .needs_selection = true};
      for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 4; ++column) {
          const std::string_view id = kMatrix.at(row).at(column);
          // One up, unless it is told otherwise.
          const bool is_one = row == column || id == "move_z";
          result.settings.push_back({.id = id,
                                     .name = id,
                                     .initial = is_one ? 1.0 : 0.0,
                                     .minimum = -kMost,
                                     .maximum = kMost});
        }
      }
      for (const std::string_view id : kSizes) {
        result.settings.push_back(
            {.id = id, .name = id, .initial = 1, .minimum = 0, .maximum = kMost});
      }
      result.settings.push_back(
          {.id = "reach", .name = "Soft within", .initial = 0, .minimum = 0, .maximum = kMost});
      return result;
    }();
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t vertices = mesh.vertices().size();
    const std::uint64_t triangles = mesh.triangles().size();
    return Weights::EstimateBytes(vertices, triangles) + vertices * sizeof(Vec3f) +
           triangles * sizeof(TriangleSource) + EstimateResultBytes(vertices, triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    Matrix4 matrix;
    for (std::size_t row = 0; row < 3; ++row) {
      for (std::size_t column = 0; column < 4; ++column) {
        matrix.at(row, column) = Setting(settings, kMatrix.at(row).at(column));
      }
    }
    Weights weights(mesh, selection, context);
    context.ReportProgress(0.3);
    if (const double reach = Setting(settings, "reach"); reach > 0) {
      weights.Spread(reach, {Setting(settings, kSizes[0]), Setting(settings, kSizes[1]),
                             Setting(settings, kSizes[2])});
    }
    context.ReportProgress(0.6);
    context.Check();
    BudgetVector<Vec3f> vertices(mesh.vertices().begin(), mesh.vertices().end(), context.memory());
    double largest_move = 0;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
      if (const double weight = weights.Of(i); weight > 0) {
        const Vec3d before = ToDouble(vertices[i]);
        vertices[i] = ToFloat(before + (matrix.TransformPoint(before) - before) * weight);
        largest_move = std::max(largest_move, Length(ToDouble(vertices[i]) - before));
      }
    }
    if (!(largest_move > 0)) {
      return {};
    }
    BudgetVector<TriangleSource> sources(mesh.triangles().size(), {}, context.memory());
    for (std::uint32_t i = 0; i < sources.size(); ++i) {
      sources[i].triangle = i;
    }
    OperationResult result = MakeOperationResult(vertices, mesh.triangles(), sources,
                                                 weights.count(), context, selection);
    result.largest_move_mm = largest_move;
    return result;
  }
};

}  // namespace

const MeshOperation& MoveVerticesOperation() {
  static const MoveVertices operation;
  return operation;
}

}  // namespace mulciber
