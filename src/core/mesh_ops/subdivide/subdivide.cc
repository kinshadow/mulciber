#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

#include "core/geometry/joined_vertices.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

using Edge = std::array<std::uint32_t, 2>;  // Joined corners, the lower number first.

Edge EdgeOf(std::uint32_t a, std::uint32_t b) { return {std::min(a, b), std::max(a, b)}; }

// Divides edges in their middle, and all triangles beside them, so that nothing comes apart. The
// surface stays where it is.
class Divider {
 public:
  Divider(const Mesh& mesh, const MeshSelection& selection, OperationContext& context)
      : context_(context),
        vertices_(mesh.vertices().begin(), mesh.vertices().end(), context.memory()),
        joined_(mesh.vertices().size(), 0, context.memory()),
        triangles_(mesh.triangles().begin(), mesh.triangles().end(), context.memory()),
        sources_(context.memory()),
        is_chosen_(mesh.triangles().size(), 0, context.memory()),
        chosen_edges_(context.memory()) {
    {
      const MemoryClaim claim(context.memory(), EstimateJoining(vertices_.size()));
      std::ranges::copy(JoinVertices(mesh.vertices()), joined_.begin());
    }
    context.Check();
    sources_.reserve(triangles_.size());
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      sources_.push_back({i, false});
    }
    for (const std::uint32_t triangle : selection.triangles) {
      if (triangle < is_chosen_.size()) {
        is_chosen_[triangle] = 1;
      }
    }
    chosen_edges_.reserve(selection.edges.size());
    for (const auto& [a, b] : selection.edges) {
      if (a < joined_.size() && b < joined_.size() && joined_[a] != joined_[b]) {
        chosen_edges_.push_back(EdgeOf(joined_[a], joined_[b]));
      }
    }
  }

  // When everything is divided once.
  static std::uint64_t EstimateBytes(std::uint64_t vertices, std::uint64_t triangles) {
    const std::uint64_t each = sizeof(Triangle) + sizeof(TriangleSource) + 1;
    // Up to three edges for each triangle, which come from both sides at first.
    const std::uint64_t edges = triangles * 3;
    return (vertices + edges) * 2 * (sizeof(Vec3f) + sizeof(std::uint32_t)) + triangles * 5 * each +
           edges * 3 * sizeof(Edge) + vertices;
  }

  // Returns how many edges were divided.
  std::size_t DivideOnce() {
    BudgetVector<Edge> edges(context_.memory());
    const auto chosen = static_cast<std::size_t>(std::ranges::count(is_chosen_, 1));
    edges.reserve(chosen * 3 + chosen_edges_.size());
    for (std::size_t i = 0; i < triangles_.size(); ++i) {
      if (is_chosen_[i] != 0) {
        for (std::size_t side = 0; side < 3; ++side) {
          const Edge edge = SideOf(triangles_[i], side);
          if (edge[0] != edge[1]) {
            edges.push_back(edge);
          }
        }
      }
    }
    edges.insert(edges.end(), chosen_edges_.begin(), chosen_edges_.end());
    std::ranges::sort(edges);
    edges.erase(std::ranges::unique(edges).begin(), edges.end());
    // Between numbers that follow each other, there is no middle.
    std::erase_if(edges, [this](const Edge& edge) {
      const Vec3f middle = Middle(edge);
      return middle == vertices_[edge[0]] || middle == vertices_[edge[1]];
    });
    context_.Check();
    if (edges.empty()) {
      return 0;
    }
    if (vertices_.size() + edges.size() > std::numeric_limits<std::uint32_t>::max()) {
      throw OperationFailure(OperationError::Kind::kOutOfMemory);
    }
    const auto first_new = static_cast<std::uint32_t>(vertices_.size());
    // So that most of the others aren't looked for.
    BudgetVector<std::uint8_t> has_any(vertices_.size(), 0, context_.memory());
    vertices_.reserve(vertices_.size() + edges.size());
    joined_.reserve(joined_.size() + edges.size());
    for (const Edge& edge : edges) {
      has_any[edge[0]] = 1;
      has_any[edge[1]] = 1;
      joined_.push_back(static_cast<std::uint32_t>(vertices_.size()));
      vertices_.push_back(Middle(edge));
    }
    const auto middle_of = [&](const Triangle& triangle, std::size_t side) {
      const Edge edge = SideOf(triangle, side);
      if (has_any[edge[0]] == 0 || has_any[edge[1]] == 0) {
        return kNone;
      }
      const auto found = std::ranges::lower_bound(edges, edge);
      return found != edges.end() && *found == edge
                 ? first_new + static_cast<std::uint32_t>(found - edges.begin())
                 : kNone;
    };
    DivideTriangles(middle_of);
    DivideChosenEdges(edges, first_new);
    return edges.size();
  }

  OperationResult Finish(std::size_t divided) const {
    MeshSelection selected;
    for (std::uint32_t i = 0; i < is_chosen_.size(); ++i) {
      if (is_chosen_[i] != 0) {
        selected.triangles.push_back(i);
      }
    }
    selected.edges.assign(chosen_edges_.begin(), chosen_edges_.end());
    return MakeOperationResult(vertices_, triangles_, sources_, divided, context_, selected);
  }

 private:
  static constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();

  Edge SideOf(const Triangle& triangle, std::size_t side) const {
    return EdgeOf(joined_[triangle.at(side)], joined_[triangle.at((side + 1) % 3)]);
  }

  Vec3f Middle(const Edge& edge) const {
    return ToFloat((ToDouble(vertices_[edge[0]]) + ToDouble(vertices_[edge[1]])) * 0.5);
  }

  double DistanceOf(std::uint32_t a, std::uint32_t b) const {
    return Length(ToDouble(vertices_[a]) - ToDouble(vertices_[b]));
  }

  template <typename MiddleOf>
  void DivideTriangles(const MiddleOf& middle_of) {
    const auto middles_of = [&middle_of](const Triangle& triangle) {
      return Triangle{middle_of(triangle, 0), middle_of(triangle, 1), middle_of(triangle, 2)};
    };
    std::size_t count = triangles_.size();
    for (const Triangle& triangle : triangles_) {
      count += static_cast<std::size_t>(3 - std::ranges::count(middles_of(triangle), kNone));
    }
    context_.Check();
    BudgetVector<Triangle> triangles(context_.memory());
    BudgetVector<TriangleSource> sources(context_.memory());
    BudgetVector<std::uint8_t> is_chosen(context_.memory());
    triangles.reserve(count);
    sources.reserve(count);
    is_chosen.reserve(count);
    for (std::size_t i = 0; i < triangles_.size(); ++i) {
      const Triangle& t = triangles_[i];
      const Triangle middles = middles_of(t);
      const auto divided = 3 - std::ranges::count(middles, kNone);
      const auto add = [&](const Triangle& triangle) {
        triangles.push_back(triangle);
        sources.push_back({sources_[i].triangle, sources_[i].is_changed || divided > 0});
        is_chosen.push_back(is_chosen_[i]);
      };
      if (divided == 0) {
        add(t);
      } else if (divided == 3) {
        add({t[0], middles[0], middles[2]});
        add({middles[0], t[1], middles[1]});
        add({middles[2], middles[1], t[2]});
        add({middles[0], middles[1], middles[2]});
      } else {
        // Turned so that the side that differs from the other two is the last one.
        std::size_t side = 0;
        while ((middles.at(side) == kNone) != (divided == 2)) {
          ++side;
        }
        const std::uint32_t a = t.at((side + 1) % 3);
        const std::uint32_t b = t.at((side + 2) % 3);
        const std::uint32_t c = t.at(side);
        if (divided == 1) {
          const std::uint32_t middle = middles.at(side);  // Between c and a.
          add({c, middle, b});
          add({middle, a, b});
          continue;
        }
        const std::uint32_t of_ab = middles.at((side + 1) % 3);
        const std::uint32_t of_bc = middles.at((side + 2) % 3);
        add({of_ab, b, of_bc});
        if (DistanceOf(a, of_bc) <= DistanceOf(c, of_ab)) {
          add({a, of_ab, of_bc});
          add({a, of_bc, c});
        } else {
          add({c, a, of_ab});
          add({c, of_ab, of_bc});
        }
      }
    }
    triangles_ = std::move(triangles);
    sources_ = std::move(sources);
    is_chosen_ = std::move(is_chosen);
  }

  void DivideChosenEdges(const BudgetVector<Edge>& edges, std::uint32_t first_new) {
    BudgetVector<Edge> halves(context_.memory());
    halves.reserve(chosen_edges_.size() * 2);
    for (const Edge& edge : chosen_edges_) {
      const auto found = std::ranges::lower_bound(edges, edge);
      if (found == edges.end() || *found != edge) {
        halves.push_back(edge);
        continue;
      }
      const auto middle = first_new + static_cast<std::uint32_t>(found - edges.begin());
      halves.push_back({edge[0], middle});
      halves.push_back({edge[1], middle});
    }
    chosen_edges_ = std::move(halves);
  }

  OperationContext& context_;
  BudgetVector<Vec3f> vertices_;
  BudgetVector<std::uint32_t> joined_;
  BudgetVector<Triangle> triangles_;
  BudgetVector<TriangleSource> sources_;
  BudgetVector<std::uint8_t> is_chosen_;  // By triangle.
  BudgetVector<Edge> chosen_edges_;
};

class Subdivide : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{
        .id = "subdivide",
        .version = 1,
        .name = "Divide",
        .doing = "Dividing triangles",
        .settings = {{.id = "times", .name = "Times", .initial = 1, .minimum = 1, .maximum = 6}},
        .settles = false,
        .needs_selection = true};
    return own_info;
  }

  // Of dividing everything once. More asks the budget as it goes.
  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t vertices = mesh.vertices().size();
    const std::uint64_t triangles = mesh.triangles().size();
    return Divider::EstimateBytes(vertices, triangles) + EstimateJoining(vertices) +
           EstimateResultBytes(vertices + triangles * 3, triangles * 4);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    Divider divider(mesh, selection, context);
    std::size_t divided = 0;
    const double times = Setting(settings, "times");
    for (int i = 0; i < times; ++i) {
      divided += divider.DivideOnce();
      context.ReportProgress((i + 1) / (times + 1));
      context.Check();
    }
    if (divided == 0) {
      return {};
    }
    return divider.Finish(divided);
  }
};

}  // namespace

const MeshOperation& SubdivideOperation() {
  static const Subdivide operation;
  return operation;
}

}  // namespace mulciber
