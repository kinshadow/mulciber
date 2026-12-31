#include <manifold/polygon.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/geometry/sides.h"
#include "core/mesh_ops/api/mesh_operation.h"
#include "core/mesh_ops/fill_holes/curved_patch.h"

namespace mulciber {
namespace {

using Edge = std::array<std::uint32_t, 2>;

// The outline of a hole, in the direction of the triangles that will fill it.
struct Loop {
  std::vector<std::uint32_t> vertices;
  Vec3d normal;  // Of the surface that will fill it. Its length is twice the area.
  Vec3d middle;
  double length = 0;
  bool is_flat = false;
  bool is_done = false;
};

class HoleFiller {
 public:
  HoleFiller(const Mesh& mesh, OperationContext& context)
      : mesh_(mesh),
        context_(context),
        table_(mesh.triangles(), mesh.vertices().size(), context.memory()),
        across_(table_.Across(context.memory())),
        vertices_(mesh.vertices().begin(), mesh.vertices().end(), context.memory()),
        triangles_(mesh.triangles().begin(), mesh.triangles().end(), context.memory()),
        sources_(context.memory()) {
    sources_.reserve(triangles_.size());
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      sources_.push_back({i, false});
    }
  }

  OperationResult Fill(const MeshSelection& selection, double largest_mm, bool uses_middle,
                       bool is_curved) {
    FindLoops();
    context_.ReportProgress(0.4);
    ChooseLoops(selection, largest_mm);
    if (is_curved) {
      FindBeside();
    }
    std::size_t count = 0;
    for (std::size_t i = 0; i < loops_.size(); ++i) {
      context_.Check();
      if (loops_[i].is_done) {
        continue;
      }
      ReportLoop(loops_[i]);
      std::vector<std::size_t> group = {i};
      if (!uses_middle) {
        const std::vector<std::size_t> inner = LoopsInside(i);
        group.insert(group.end(), inner.begin(), inner.end());
      }
      const std::size_t first = triangles_.size();
      if (uses_middle || !FillFlat(group)) {
        for (const std::size_t loop : group) {
          FillFromMiddle(loops_[loop]);
        }
      }
      if (is_curved) {
        MakeCurved(group, first);
      }
      for (const std::size_t loop : group) {
        loops_[loop].is_done = true;
        ++count;
      }
      context_.ReportProgress(0.4 + 0.5 * static_cast<double>(i + 1) /
                                        static_cast<double>(loops_.size()));
    }
    if (count == 0) {
      return {};
    }
    return MakeOperationResult(vertices_, triangles_, sources_, count, context_);
  }

 private:
  Vec3d Place(std::uint32_t vertex) const { return ToDouble(vertices_[vertex]); }

  // Follows open sides from corner to corner. Where several begin at one corner, the one that is
  // reached by turning around the corner through the triangles is the next of the same hole.
  void FindLoops() {
    BudgetVector<std::uint8_t> is_used(across_.size(), 0, context_.memory());
    for (Side first = 0; first < across_.size(); ++first) {
      if (across_[first] != kNoSide || is_used[first] != 0) {
        continue;
      }
      std::vector<std::uint32_t> path;
      std::unordered_map<std::uint32_t, std::size_t> places;
      for (Side side = first; side != kNoSide && is_used[side] == 0; side = NextOpen(side)) {
        is_used[side] = 1;
        const std::uint32_t from = SideStart(mesh_.triangles(), side);
        places[from] = path.size();
        path.push_back(from);
        const std::uint32_t to = SideEnd(mesh_.triangles(), side);
        if (const auto start = places.find(to); start != places.end()) {
          // The way came back to itself, so this much is a hole of its own.
          TakeLoop(path, places, start->second);
        }
      }
      // What is left doesn't close, because of other faults.
    }
    // The largest are the most likely to have others inside.
    std::ranges::stable_sort(loops_, std::ranges::greater(),
                             [](const Loop& loop) { return Length(loop.normal); });
  }

  void TakeLoop(std::vector<std::uint32_t>& path,
                std::unordered_map<std::uint32_t, std::size_t>& places, std::size_t start) {
    Loop loop;
    loop.vertices.assign(path.begin() + static_cast<std::ptrdiff_t>(start), path.end());
    for (const std::uint32_t vertex : loop.vertices) {
      places.erase(vertex);
    }
    path.resize(start);
    if (loop.vertices.size() < 3) {
      return;
    }
    // The triangles beyond go along the hole the other way.
    std::ranges::reverse(loop.vertices);
    Measure(loop);
    loops_.push_back(std::move(loop));
  }

  void Measure(Loop& loop) const {
    const Vec3d first = Place(loop.vertices.front());
    Vec3d previous = Place(loop.vertices.back());
    for (const std::uint32_t vertex : loop.vertices) {
      const Vec3d place = Place(vertex);
      loop.normal = loop.normal + Cross(previous - first, place - first);
      loop.middle = loop.middle + place * (1.0 / static_cast<double>(loop.vertices.size()));
      loop.length += Length(place - previous);
      previous = place;
    }
    const double size = Length(loop.normal);
    if (size > 0) {
      constexpr double kFlatness = 1e-4;  // Of the length of the outline.
      loop.is_flat = std::ranges::all_of(loop.vertices, [&](std::uint32_t vertex) {
        return std::abs(Dot(loop.normal, Place(vertex) - loop.middle)) / size <=
               kFlatness * loop.length;
      });
    }
  }

  Side NextOpen(Side side) const {
    // Turns around the corner where `side` ends.
    Side next = NextSide(side);
    for (std::size_t i = 0; i < across_.size(); ++i) {
      const Side other = across_[next];
      if (other == kNoSide) {
        return next;
      }
      if (other == kManySides ||
          SideStart(mesh_.triangles(), other) == SideStart(mesh_.triangles(), next)) {
        return kNoSide;  // Another fault is in the way.
      }
      next = NextSide(other);
    }
    return kNoSide;
  }

  void ChooseLoops(const MeshSelection& selection, double largest_mm) {
    std::vector<Edge> chosen = selection.edges;
    for (Edge& edge : chosen) {
      std::ranges::sort(edge);
    }
    std::ranges::sort(chosen);
    std::erase_if(loops_, [&](const Loop& loop) {
      if (largest_mm > 0 && loop.length > largest_mm) {
        return true;
      }
      if (chosen.empty()) {
        return false;
      }
      std::uint32_t previous = loop.vertices.back();
      for (const std::uint32_t vertex : loop.vertices) {
        if (std::ranges::binary_search(
                chosen, Edge{std::min(previous, vertex), std::max(previous, vertex)})) {
          return false;
        }
        previous = vertex;
      }
      return true;
    });
  }

  void ReportLoop(const Loop& loop) {
    std::vector<std::uint32_t> beside;
    std::uint32_t previous = loop.vertices.back();
    for (const std::uint32_t vertex : loop.vertices) {
      for (const SideTable::Entry& entry : table_.Find(previous, vertex)) {
        beside.push_back(entry.side / 3);
      }
      previous = vertex;
    }
    context_.ReportArea(beside);
  }

  // The triangles of the mesh at each corner of a hole.
  void FindBeside() {
    for (const Loop& loop : loops_) {
      for (const std::uint32_t vertex : loop.vertices) {
        beside_.try_emplace(vertex);
      }
    }
    for (std::uint32_t i = 0; i < mesh_.triangles().size(); ++i) {
      for (const std::uint32_t corner : mesh_.triangles()[i]) {
        if (const auto found = beside_.find(corner); found != beside_.end()) {
          found->second.push_back(i);
        }
      }
    }
  }

  void MakeCurved(std::span<const std::size_t> group, std::size_t first) {
    std::vector<std::uint32_t> numbers;
    double length = 0;
    std::size_t corner_count = 0;
    for (const std::size_t number : group) {
      const Loop& loop = loops_[number];
      length += loop.length;
      corner_count += loop.vertices.size();
      for (const std::uint32_t vertex : loop.vertices) {
        const std::vector<std::uint32_t>& found = beside_.at(vertex);
        numbers.insert(numbers.end(), found.begin(), found.end());
      }
    }
    std::ranges::sort(numbers);
    const auto rest = std::ranges::unique(numbers);
    numbers.erase(rest.begin(), rest.end());
    std::vector<Triangle> beside;
    beside.reserve(numbers.size());
    for (const std::uint32_t number : numbers) {
      beside.push_back(mesh_.triangles()[number]);
    }
    mulciber::MakeCurved(vertices_, triangles_, first, beside,
                         length / static_cast<double>(corner_count), context_);
    sources_.resize(triangles_.size());
  }

  static manifold::vec2 OnPlane(const Vec3d& point, const Vec3d& x, const Vec3d& y) {
    return {Dot(point, x), Dot(point, y)};
  }

  static std::pair<Vec3d, Vec3d> PlaneAxes(const Vec3d& normal) {
    const Vec3d z = Normalized(normal);
    const Vec3d x = Normalized(std::abs(z.x) < 0.7 ? Cross(z, {1, 0, 0}) : Cross(z, {0, 1, 0}));
    return {x, Cross(z, x)};
  }

  bool IsInside(const Vec3d& point, const Loop& loop) const {
    const auto [x, y] = PlaneAxes(loop.normal);
    const manifold::vec2 p = OnPlane(point, x, y);
    bool result = false;
    manifold::vec2 a = OnPlane(Place(loop.vertices.back()), x, y);
    for (const std::uint32_t vertex : loop.vertices) {
      const manifold::vec2 b = OnPlane(Place(vertex), x, y);
      if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
        result = !result;
      }
      a = b;
    }
    return result;
  }

  // Holes that lie in the plane of this one, inside its outline, and face the other way. The end of
  // a tube has two outlines, for example, and what is missing is the ring between them.
  std::vector<std::size_t> LoopsInside(std::size_t outer) const {
    std::vector<std::size_t> result;
    const Loop& around = loops_[outer];
    if (!around.is_flat) {
      return result;
    }
    const Vec3d normal = Normalized(around.normal);
    for (std::size_t i = outer + 1; i < loops_.size(); ++i) {
      const Loop& loop = loops_[i];
      constexpr double kOpposite = -0.9999;
      if (!loop.is_done && loop.is_flat && Dot(Normalized(loop.normal), normal) < kOpposite &&
          std::abs(Dot(normal, loop.middle - around.middle)) <= 1e-4 * around.length &&
          IsInside(Place(loop.vertices.front()), around)) {
        result.push_back(i);
      }
    }
    return result;
  }

  // Fills the area between the first loop and the others, with no new corners. Returns false if
  // that isn't possible.
  bool FillFlat(std::span<const std::size_t> group) {
    const Loop& around = loops_[group.front()];
    if (Length(around.normal) == 0) {
      return false;
    }
    const auto [x, y] = PlaneAxes(around.normal);
    manifold::PolygonsIdx polygons;
    std::vector<Edge> outline;
    std::size_t corner_count = 0;
    for (const std::size_t number : group) {
      const Loop& loop = loops_[number];
      manifold::SimplePolygonIdx polygon;
      polygon.reserve(loop.vertices.size());
      std::uint32_t previous = loop.vertices.back();
      for (const std::uint32_t vertex : loop.vertices) {
        polygon.push_back({OnPlane(Place(vertex) - around.middle, x, y), static_cast<int>(vertex)});
        outline.push_back({previous, vertex});
        previous = vertex;
      }
      corner_count += loop.vertices.size();
      polygons.push_back(std::move(polygon));
    }
    std::ranges::sort(outline);
    const MemoryClaim claim(context_.memory(), corner_count * kBytesForCorner);
    std::vector<Triangle> filling;
    try {
      for (const manifold::ivec3& triangle : manifold::TriangulateIdx(polygons)) {
        filling.push_back({static_cast<std::uint32_t>(triangle.x),
                           static_cast<std::uint32_t>(triangle.y),
                           static_cast<std::uint32_t>(triangle.z)});
      }
    } catch (const std::bad_alloc&) {
      throw;
    } catch (const std::exception&) {
      return false;
    }
    if (!IsGood(filling, outline)) {
      return false;
    }
    for (const Triangle& triangle : filling) {
      triangles_.push_back(triangle);
      sources_.push_back({});
    }
    return true;
  }

  // True if the triangles have the outline as their border, and no edge that the mesh already has.
  bool IsGood(std::span<const Triangle> filling, std::span<const Edge> outline) const {
    std::vector<Edge> inner;
    std::size_t on_outline = 0;
    for (const Triangle& triangle : filling) {
      for (std::size_t i = 0; i < 3; ++i) {
        const Edge edge = {triangle.at(i), triangle.at((i + 1) % 3)};
        if (std::ranges::binary_search(outline, edge)) {
          ++on_outline;
        } else {
          inner.push_back(edge);
        }
      }
    }
    std::ranges::sort(inner);
    return on_outline == outline.size() && std::ranges::adjacent_find(inner) == inner.end() &&
           std::ranges::all_of(inner, [&](const Edge& edge) {
             return edge[0] != edge[1] &&
                    std::ranges::binary_search(inner, Edge{edge[1], edge[0]}) &&
                    table_.Find(edge[0], edge[1]).empty();
           });
  }

  // Joins every edge of the outline to a new corner in the middle.
  void FillFromMiddle(const Loop& loop) {
    if (loop.vertices.size() == 3) {
      triangles_.push_back({loop.vertices[0], loop.vertices[1], loop.vertices[2]});
      sources_.push_back({});
      return;
    }
    const auto middle = static_cast<std::uint32_t>(vertices_.size());
    vertices_.push_back(ToFloat(loop.middle));
    std::uint32_t previous = loop.vertices.back();
    for (const std::uint32_t vertex : loop.vertices) {
      triangles_.push_back({previous, vertex, middle});
      sources_.push_back({});
      previous = vertex;
    }
  }

  // What the triangulation needs, measured.
  static constexpr std::uint64_t kBytesForCorner = 400;

  const Mesh& mesh_;
  OperationContext& context_;
  SideTable table_;
  BudgetVector<Side> across_;
  BudgetVector<Vec3f> vertices_;
  BudgetVector<Triangle> triangles_;
  BudgetVector<TriangleSource> sources_;
  std::vector<Loop> loops_;
  std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> beside_;  // By the vertex.
};

class FillHoles : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{
        .id = "fill_holes",
        .version = 1,
        .name = "Fill holes",
        .doing = "Filling holes",
        .settings = {{.id = "largest",
                      .name = "Longest outline, or 0 for any",
                      .initial = 0,
                      .minimum = 0,
                      .maximum = 100'000,
                      .is_length = true},
                     {.id = "uses_middle",
                      .name = "Join each outline to one point in its middle",
                      .initial = 0,
                      .is_switch = true},
                     {.id = "is_curved",
                      .name = "Go on as the surface around it does",
                      .initial = 0,
                      .is_switch = true}},
        .needs_joined = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    // Depends on how large the holes are. A list that grows takes up to three times its size.
    return SideTable::EstimateBytes(triangles, vertices) +
           triangles * (sizeof(Side) * 3 + 3 * (sizeof(Triangle) + sizeof(TriangleSource))) +
           vertices * 3 * sizeof(Vec3f) + EstimateResultBytes(vertices, triangles) * 2 + 4096;
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    return HoleFiller(mesh, context)
        .Fill(selection, Setting(settings, "largest"), Setting(settings, "uses_middle") != 0,
              Setting(settings, "is_curved") != 0);
  }
};

}  // namespace

const MeshOperation& FillHolesOperation() {
  static const FillHoles operation;
  return operation;
}

}  // namespace mulciber
