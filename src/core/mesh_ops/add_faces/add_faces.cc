#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "core/geometry/bridge.h"
#include "core/geometry/joined_vertices.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

using Edge = std::array<std::uint32_t, 2>;

// Edges that follow each other, in the direction of the triangles beside them.
struct Chain {
  std::vector<std::uint32_t> corners;
  bool is_loop = false;  // Its last corner is beside the first.
};

// Adds triangles between edges that are open, or between three or four corners. All corners here
// are the first ones at their place.
class FaceMaker {
 public:
  FaceMaker(const Mesh& mesh, OperationContext& context)
      : mesh_(mesh), context_(context), joined_(mesh.vertices().size(), 0, context.memory()) {
    const MemoryClaim claim(context.memory(), EstimateJoining(mesh.vertices().size()));
    std::ranges::copy(JoinVertices(mesh.vertices()), joined_.begin());
    context.Check();
  }

  std::vector<Triangle> Between(const MeshSelection& selection) const {
    if (selection.triangles.empty() && selection.edges.empty()) {
      return BetweenCorners(selection.vertices);
    }
    const std::vector<Chain> chains = ChainsOf(OpenEdges(selection));
    if (chains.size() == 1) {
      // Without the edge from its end to its start, that one is new.
      return Filled(chains[0].corners);
    }
    if (chains.size() != 2 || chains[0].is_loop != chains[1].is_loop) {
      return {};
    }
    return chains[0].is_loop ? Bridged(chains[0].corners, chains[1].corners)
                             : Strip(chains[0].corners, chains[1].corners);
  }

  static std::uint64_t EstimateBytes(const Mesh& mesh) {
    return mesh.vertices().size() * sizeof(std::uint32_t) +
           std::max(EstimateJoining(mesh.vertices().size()),
                    mesh.triangles().size() * 3 * kBytesForEdge + kMostCells * kBytesForCell);
  }

 private:
  // For each selected edge, in all the lists that it can be in.
  static constexpr std::uint64_t kBytesForEdge = 160;
  static constexpr std::size_t kMostCells = 4'000'000;
  static constexpr std::uint64_t kBytesForCell = sizeof(float) + sizeof(std::uint16_t);

  Vec3d Place(std::uint32_t corner) const { return ToDouble(mesh_.vertices()[corner]); }
  static double AreaOf(const Vec3d& a, const Vec3d& b, const Vec3d& c) {
    return Length(Cross(b - a, c - a)) / 2;
  }
  std::vector<Vec3d> PlacesOf(std::span<const std::uint32_t> corners) const {
    std::vector<Vec3d> result;
    result.reserve(corners.size());
    for (const std::uint32_t corner : corners) {
      result.push_back(Place(corner));
    }
    return result;
  }

  // Those of the selection with one triangle, as that one goes along them.
  std::vector<Edge> OpenEdges(const MeshSelection& selection) const {
    struct Found {
      Edge edge = {};
      Edge direction = {};
      std::uint32_t count = 0;
    };
    const std::uint64_t most = selection.triangles.size() * 3 + selection.edges.size();
    const MemoryClaim claim(context_.memory(), most * kBytesForEdge);
    std::vector<Found> edges;
    edges.reserve(most);
    const auto add = [&edges](std::uint32_t a, std::uint32_t b) {
      if (a != b) {
        edges.push_back({.edge = {std::min(a, b), std::max(a, b)}});
      }
    };
    for (const std::uint32_t triangle : selection.triangles) {
      if (triangle < mesh_.triangles().size()) {
        const Triangle t = JoinedCorners(triangle);
        add(t[0], t[1]);
        add(t[1], t[2]);
        add(t[2], t[0]);
      }
    }
    for (const auto& [a, b] : selection.edges) {
      if (a < joined_.size() && b < joined_.size()) {
        add(joined_[a], joined_[b]);
      }
    }
    std::ranges::sort(edges, {}, &Found::edge);
    edges.erase(std::ranges::unique(edges, {}, &Found::edge).begin(), edges.end());
    for (std::uint32_t i = 0; i < mesh_.triangles().size(); ++i) {
      const Triangle t = JoinedCorners(i);
      for (std::size_t side = 0; side < 3; ++side) {
        const std::uint32_t a = t.at(side);
        const std::uint32_t b = t.at((side + 1) % 3);
        const Edge edge = {std::min(a, b), std::max(a, b)};
        const auto found = std::ranges::lower_bound(edges, edge, {}, &Found::edge);
        if (found != edges.end() && found->edge == edge) {
          ++found->count;
          found->direction = {a, b};
        }
      }
    }
    context_.Check();
    std::vector<Edge> result;
    for (const Found& edge : edges) {
      if (edge.count == 1) {
        result.push_back(edge.direction);
      }
    }
    return result;
  }

  // Empty if it isn't clear at a corner where to go on.
  static std::vector<Chain> ChainsOf(std::span<const Edge> edges) {
    std::map<std::uint32_t, std::uint32_t> next;
    std::map<std::uint32_t, std::uint32_t> previous;
    for (const auto& [from, to] : edges) {
      if (!next.try_emplace(from, to).second || !previous.try_emplace(to, from).second) {
        return {};
      }
    }
    std::vector<Chain> result;
    while (!next.empty()) {
      const std::uint32_t any = next.begin()->first;
      std::uint32_t start = any;
      for (auto found = previous.find(start); found != previous.end() && found->second != any;
           found = previous.find(start)) {
        start = found->second;
      }
      Chain chain{.corners = {start}};
      for (auto found = next.find(start); found != next.end(); found = next.find(start)) {
        start = found->second;
        next.erase(found);
        if (start == chain.corners.front()) {
          chain.is_loop = true;
          break;
        }
        chain.corners.push_back(start);
      }
      result.push_back(std::move(chain));
    }
    return result;
  }

  // The triangles with the smallest area together that close this outline. For a flat one, they
  // don't overlap.
  std::vector<Triangle> Filled(std::span<const std::uint32_t> corners) const {
    const std::size_t count = corners.size();
    if (count < 3) {
      return {};
    }
    if (count * count > kMostCells || count > kMostFilled) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    const MemoryClaim claim(context_.memory(), count * count * kBytesForCell);
    const std::vector<Vec3d> places = PlacesOf(corners);
    std::vector<float> costs(count * count, 0);
    std::vector<std::uint16_t> choices(count * count, 0);
    for (std::size_t length = 2; length < count; ++length) {
      context_.Check();
      for (std::size_t from = 0; from + length < count; ++from) {
        const std::size_t to = from + length;
        double best = std::numeric_limits<double>::infinity();
        for (std::size_t between = from + 1; between < to; ++between) {
          const double cost = AreaOf(places[from], places[between], places[to]) +
                              static_cast<double>(costs[from * count + between]) +
                              static_cast<double>(costs[between * count + to]);
          if (cost < best) {
            best = cost;
            choices[from * count + to] = static_cast<std::uint16_t>(between);
          }
        }
        costs[from * count + to] = static_cast<float>(best);
      }
    }
    std::vector<Triangle> result;
    std::vector<std::array<std::size_t, 2>> open = {{0, count - 1}};
    while (!open.empty()) {
      const auto [from, to] = open.back();
      open.pop_back();
      if (to - from < 2) {
        continue;
      }
      const std::size_t between = choices[from * count + to];
      // Against the direction of the outline, as the other triangles go along it.
      result.push_back({corners[to], corners[between], corners[from]});
      open.push_back({from, between});
      open.push_back({between, to});
    }
    return result;
  }

  std::vector<Triangle> Bridged(std::span<const std::uint32_t> first,
                                std::span<const std::uint32_t> second) const {
    const std::uint64_t cells = std::uint64_t{first.size()} * second.size();
    if (cells > kMostCells) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    constexpr std::uint64_t kBytes = 3;
    const MemoryClaim claim(context_.memory(), cells * kBytes);
    std::optional<std::vector<Triangle>> band = BridgeOutlines(PlacesOf(first), PlacesOf(second));
    context_.Check();
    if (!band) {
      return {};
    }
    for (Triangle& triangle : *band) {
      for (std::uint32_t& corner : triangle) {
        corner = corner < first.size() ? first[corner] : second[corner - first.size()];
      }
    }
    return *std::move(band);
  }

  // Between two rows of edges, from end to end, with the smallest area.
  std::vector<Triangle> Strip(std::span<const std::uint32_t> first,
                              std::vector<std::uint32_t> second) const {
    // The edges of a gap run opposite ways.
    std::ranges::reverse(second);
    const std::size_t columns = second.size();
    if (first.size() * columns > kMostCells) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    const MemoryClaim claim(context_.memory(), first.size() * columns * kBytesForCell);
    const std::vector<Vec3d> p = PlacesOf(first);
    const std::vector<Vec3d> q = PlacesOf(second);
    std::vector<float> costs(p.size() * columns, 0);
    std::vector<std::uint8_t> came_along_first(p.size() * columns, 0);
    constexpr double kNever = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < p.size(); ++i) {
      context_.Check();
      for (std::size_t j = i == 0 ? 1 : 0; j < columns; ++j) {
        const double along_first = i == 0 ? kNever
                                          : static_cast<double>(costs[(i - 1) * columns + j]) +
                                                AreaOf(p[i - 1], p[i], q[j]);
        const double along_second =
            j == 0 ? kNever
                   : static_cast<double>(costs[i * columns + j - 1]) + AreaOf(q[j - 1], q[j], p[i]);
        came_along_first[i * columns + j] = along_first < along_second ? 1 : 0;
        costs[i * columns + j] = static_cast<float>(std::min(along_first, along_second));
      }
    }
    std::vector<Triangle> result;
    for (std::size_t i = p.size() - 1, j = columns - 1; i + j > 0;) {
      if (came_along_first[i * columns + j] != 0) {
        result.push_back({first[i], first[i - 1], second[j]});
        --i;
      } else {
        result.push_back({second[j - 1], second[j], first[i]});
        --j;
      }
    }
    return result;
  }

  // One triangle, or two for four corners.
  std::vector<Triangle> BetweenCorners(std::span<const std::uint32_t> chosen) const {
    std::vector<std::uint32_t> corners;
    for (const std::uint32_t vertex : chosen) {
      if (vertex < joined_.size() && std::ranges::find(corners, joined_[vertex]) == corners.end()) {
        corners.push_back(joined_[vertex]);
      }
      if (corners.size() > 4) {
        return {};
      }
    }
    if (corners.size() < 3) {
      return {};
    }
    if (corners.size() == 4) {
      // Around the shortest way, so that the sides don't cross.
      const auto length = [this](const std::vector<std::uint32_t>& around) {
        double sum = 0;
        for (std::size_t i = 0; i < around.size(); ++i) {
          sum += Length(Place(around[i]) - Place(around[(i + 1) % around.size()]));
        }
        return sum;
      };
      const std::uint32_t a = corners[0];
      const std::uint32_t b = corners[1];
      const std::uint32_t c = corners[2];
      const std::uint32_t d = corners[3];
      for (const auto& other :
           {std::vector<std::uint32_t>{a, c, b, d}, std::vector<std::uint32_t>{a, b, d, c}}) {
        if (length(other) < length(corners)) {
          corners = other;
        }
      }
    }
    // Which way round: against the triangles beside it, or else as the surface looks there.
    int same = 0;
    Vec3d outwards;
    for (std::uint32_t i = 0; i < mesh_.triangles().size(); ++i) {
      const Triangle t = JoinedCorners(i);
      const auto touches = std::ranges::count_if(t, [&corners](std::uint32_t corner) {
        return std::ranges::find(corners, corner) != corners.end();
      });
      if (touches == 0) {
        continue;
      }
      if (touches == 3 && corners.size() == 3) {
        return {};  // It is there already.
      }
      const Vec3d a = Place(t[0]);
      outwards = outwards + Cross(Place(t[1]) - a, Place(t[2]) - a);
      for (std::size_t side = 0; side < 3; ++side) {
        for (std::size_t k = 0; k < corners.size(); ++k) {
          const std::uint32_t from = corners[k];
          const std::uint32_t to = corners[(k + 1) % corners.size()];
          if (t.at(side) == from && t.at((side + 1) % 3) == to) {
            ++same;
          } else if (t.at(side) == to && t.at((side + 1) % 3) == from) {
            --same;
          }
        }
      }
    }
    context_.Check();
    const Vec3d a = Place(corners[0]);
    const Vec3d normal = Cross(Place(corners[1]) - a, Place(corners[2]) - a);
    // Filled() turns it once more.
    const bool goes_with_others = same != 0 ? same > 0 : Dot(normal, outwards) < 0;
    if (!goes_with_others) {
      std::ranges::reverse(corners);
    }
    return Filled(corners);
  }

  Triangle JoinedCorners(std::uint32_t triangle) const {
    const Triangle& t = mesh_.triangles()[triangle];
    return {joined_[t[0]], joined_[t[1]], joined_[t[2]]};
  }

  static constexpr std::size_t kMostFilled = 1000;

  const Mesh& mesh_;
  OperationContext& context_;
  BudgetVector<std::uint32_t> joined_;
};

class AddFaces : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "add_faces",
                                        .version = 1,
                                        .name = "Add Faces",
                                        .doing = "Adding faces",
                                        .settings = {},
                                        .needs_selection = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    return FaceMaker::EstimateBytes(mesh) +
           triangles * 2 * (sizeof(Triangle) + sizeof(TriangleSource)) +
           EstimateResultBytes(mesh.vertices().size(), triangles * 2);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& /*settings*/,
                        OperationContext& context) const override {
    const std::vector<Triangle> added = FaceMaker(mesh, context).Between(selection);
    if (added.empty()) {
      return {};
    }
    context.ReportProgress(0.7);
    BudgetVector<Triangle> triangles(context.memory());
    BudgetVector<TriangleSource> sources(context.memory());
    triangles.reserve(mesh.triangles().size() + added.size());
    sources.reserve(mesh.triangles().size() + added.size());
    triangles.assign(mesh.triangles().begin(), mesh.triangles().end());
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      sources.push_back({i, false});
    }
    MeshSelection selected;
    for (const Triangle& triangle : added) {
      selected.triangles.push_back(static_cast<std::uint32_t>(triangles.size()));
      triangles.push_back(triangle);
      sources.push_back({});
    }
    return MakeOperationResult(mesh.vertices(), triangles, sources, added.size(), context,
                               selected);
  }
};

}  // namespace

const MeshOperation& AddFacesOperation() {
  static const AddFaces operation;
  return operation;
}

}  // namespace mulciber
