#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "core/geometry/joined_vertices.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();

using Edge = std::array<std::uint32_t, 2>;

constexpr Edge Sorted(std::uint32_t a, std::uint32_t b) { return a < b ? Edge{a, b} : Edge{b, a}; }

// A side of a triangle, going around it.
struct Side {
  Edge edge = {};  // Joined numbers, the lower one first.
  std::uint32_t triangle = 0;
  std::uint8_t corner = 0;  // Where it starts.
  bool goes_up = false;     // From the lower to the higher number.

  friend auto operator<=>(const Side&, const Side&) = default;
};

// What is pulled, and how far.
struct Pull {
  Vec3d move;           // In units of the mesh.
  double distance = 0;  // Along the direction of each corner itself, in millimeters.
  Vec3d size;           // How many millimeters one unit along each axis is.
  double tip_mm = 0;    // How large the face around a single corner is.
  bool keeps_original = false;
};

// Pulls parts of a surface out of it. Corners in the same place count as one for finding the
// outline, and otherwise keep their own numbers.
class Extruder {
 public:
  Extruder(const Mesh& mesh, const Pull& pull, OperationContext& context)
      : pull_(pull),
        context_(context),
        vertices_(mesh.vertices().begin(), mesh.vertices().end(), context.memory()),
        joined_(mesh.vertices().size(), 0, context.memory()),
        triangles_(mesh.triangles().begin(), mesh.triangles().end(), context.memory()),
        sources_(mesh.triangles().size(), {}, context.memory()),
        is_pulled_(mesh.triangles().size(), 0, context.memory()),
        copies_(context.memory()),
        offsets_(context.memory()) {
    const MemoryClaim claim(context.memory(), EstimateJoining(vertices_.size()));
    std::ranges::copy(JoinVertices(vertices_), joined_.begin());
    for (std::uint32_t i = 0; i < sources_.size(); ++i) {
      sources_[i].triangle = i;
    }
  }

  // In the worst case, every triangle is pulled out by itself, or every corner is cut off.
  static std::uint64_t EstimateBytes(std::uint64_t vertices, std::uint64_t triangles) {
    const std::uint64_t all_vertices = 2 * (vertices + 6 * triangles);
    const std::uint64_t all_triangles = 32 * triangles;
    return EstimateJoining(vertices) +
           all_vertices * (sizeof(Vec3f) + 2 * sizeof(std::uint32_t) + sizeof(Vec3d)) +
           all_triangles * (sizeof(Triangle) + sizeof(TriangleSource) + 1) +
           triangles * 12 * (sizeof(Side) + sizeof(Edge)) +
           EstimateResultBytes(all_vertices, all_triangles);
  }

  OperationResult Run(const MeshSelection& selection) {
    MeshSelection selected;
    BudgetVector<std::uint32_t> tips(context_.memory());
    if (!selection.vertices.empty()) {
      CutTips(selection.vertices, tips);
    }
    for (const std::uint32_t triangle : selection.triangles) {
      if (triangle < is_pulled_.size()) {
        is_pulled_[triangle] = 1;
      }
    }
    BudgetVector<Side> strips(context_.memory());
    FindStrips(selection.edges, strips);
    context_.ReportProgress(0.3);
    context_.Check();
    BudgetVector<Side> outline(context_.memory());
    FindOutline(outline);
    context_.ReportProgress(0.5);
    context_.Check();
    const auto pulled_count = static_cast<std::size_t>(std::ranges::count(is_pulled_, 1));
    if (pulled_count + strips.size() == 0) {
      return {};
    }
    FindOffsets(strips);
    if (!(largest_move_ > 0)) {
      return {};
    }
    context_.ReportProgress(0.7);
    context_.Check();

    const bool keeps_original = pull_.keeps_original && pulled_count > 0 && IsOpen(outline);
    // Pulled backwards, the old surface is the front, and everything else has to face the other
    // way.
    const bool is_backward = keeps_original && GoesBackward();
    copies_.assign(vertices_.size(), kNone);
    const std::size_t new_count =
        2 * (outline.size() + strips.size()) + (keeps_original ? pulled_count : 0);
    triangles_.reserve(triangles_.size() + new_count);
    sources_.reserve(sources_.size() + new_count);
    vertices_.reserve(vertices_.size() + CountToCopy(outline, strips));
    for (const Side& side : outline) {
      // The surface beside it goes from b to a, or did.
      const auto [a, b] = CornersOf(side);
      AddBand(a, b, is_backward);
    }
    for (const Side& side : strips) {
      // Next to an open edge from a to b, the strip goes from b to a.
      const auto [a, b] = CornersOf(side);
      AddBand(b, a, false);
      selected.edges.push_back({CopyOf(a), CopyOf(b)});
    }
    const std::size_t old_count = is_pulled_.size();
    for (std::uint32_t i = 0; i < old_count; ++i) {
      if (is_pulled_[i] == 0) {
        continue;
      }
      const Triangle old = triangles_[i];
      Triangle& moved = triangles_[i];
      for (std::uint32_t& corner : moved) {
        corner = CopyOf(corner);
      }
      // Around a single corner, only that is what was selected.
      if (tips.empty()) {
        selected.triangles.push_back(i);
      }
      if (keeps_original) {
        triangles_.push_back(is_backward ? old : Triangle{old[0], old[2], old[1]});
        sources_.push_back({sources_[i].triangle, !is_backward});
        if (is_backward) {
          std::swap(moved[1], moved[2]);
          sources_[i].is_changed = true;
        }
      }
    }
    for (const std::uint32_t tip : tips) {
      if (copies_[tip] != kNone) {
        selected.vertices.push_back(copies_[tip]);
      }
    }
    OperationResult result = MakeOperationResult(vertices_, triangles_, sources_,
                                                 pulled_count + strips.size(), context_, selected);
    result.largest_move_mm = largest_move_;
    return result;
  }

 private:
  // Two numbers of vertices, in the order in which the triangle goes around.
  Edge CornersOf(const Side& side) const {
    const Triangle& triangle = triangles_[side.triangle];
    return {triangle.at(side.corner), triangle.at((side.corner + 1U) % 3)};
  }

  Side SideOf(std::uint32_t triangle, std::uint8_t corner) const {
    const std::uint32_t a = joined_[triangles_[triangle].at(corner)];
    const std::uint32_t b = joined_[triangles_[triangle].at((corner + 1U) % 3)];
    return {Sorted(a, b), triangle, corner, a < b};
  }

  // In millimeters.
  Vec3d Place(std::uint32_t vertex) const {
    const Vec3f& p = vertices_[vertex];
    return {p.x * pull_.size.x, p.y * pull_.size.y, p.z * pull_.size.z};
  }

  // Makes a small face around each of these corners, by cutting the triangles there.
  void CutTips(std::span<const std::uint32_t> wanted, BudgetVector<std::uint32_t>& tips) {
    BudgetVector<std::uint8_t> is_cut(joined_.size(), 0, context_.memory());
    for (const std::uint32_t vertex : wanted) {
      if (vertex < joined_.size()) {
        is_cut[joined_[vertex]] = 1;
      }
    }
    const auto is_whole = [this](const Triangle& t) {
      const std::array joined = {joined_[t[0]], joined_[t[1]], joined_[t[2]]};
      return joined[0] != joined[1] && joined[1] != joined[2] && joined[2] != joined[0];
    };
    // From a corner that is cut towards another, a new corner for each such edge.
    BudgetVector<Edge> ways(context_.memory());
    std::size_t way_count = 0;
    const auto for_each_way = [&](const auto& use) {
      for (const Triangle& triangle : triangles_) {
        if (!is_whole(triangle)) {
          continue;
        }
        for (std::size_t i = 0; i < 3; ++i) {
          const std::uint32_t from = joined_[triangle.at(i)];
          if (is_cut[from] != 0) {
            use(Edge{from, joined_[triangle.at((i + 1) % 3)]});
            use(Edge{from, joined_[triangle.at((i + 2) % 3)]});
          }
        }
      }
    };
    for_each_way([&way_count](const Edge& /*way*/) { ++way_count; });
    ways.reserve(way_count);
    for_each_way([&ways](const Edge& way) { ways.push_back(way); });
    std::ranges::sort(ways);
    ways.erase(std::ranges::unique(ways).begin(), ways.end());

    const auto first_new = static_cast<std::uint32_t>(vertices_.size());
    vertices_.reserve(vertices_.size() + ways.size());
    joined_.reserve(joined_.size() + ways.size());
    for (const auto& [from, to] : ways) {
      // Less than half, as the other end may be cut as well.
      constexpr double kMost = 0.4;
      const double length = Length(Place(to) - Place(from));
      const double share = length > 0 ? std::min(pull_.tip_mm / length, kMost) : kMost;
      const Vec3d start = ToDouble(vertices_[from]);
      joined_.push_back(static_cast<std::uint32_t>(vertices_.size()));
      vertices_.push_back(ToFloat(start + (ToDouble(vertices_[to]) - start) * share));
    }
    const auto point = [&](std::uint32_t from, std::uint32_t to) {
      const auto found = std::ranges::lower_bound(ways, Edge{joined_[from], joined_[to]});
      return first_new + static_cast<std::uint32_t>(found - ways.begin());
    };

    const std::size_t old_count = triangles_.size();
    // Each cut corner adds two triangles.
    triangles_.reserve(old_count + way_count);
    sources_.reserve(old_count + way_count);
    is_pulled_.reserve(old_count + way_count);
    for (std::uint32_t i = 0; i < old_count; ++i) {
      const Triangle triangle = triangles_[i];
      const TriangleSource source{sources_[i].triangle, true};
      std::array<std::uint32_t, 6> rest = {};
      std::size_t rest_count = 0;
      for (std::size_t k = 0; k < 3 && is_whole(triangle); ++k) {
        const std::uint32_t corner = triangle.at(k);
        if (is_cut[joined_[corner]] == 0) {
          rest.at(rest_count++) = corner;
          continue;
        }
        const std::uint32_t next = point(corner, triangle.at((k + 1) % 3));
        const std::uint32_t last = point(corner, triangle.at((k + 2) % 3));
        rest.at(rest_count++) = last;
        rest.at(rest_count++) = next;
        triangles_.push_back({corner, next, last});
        sources_.push_back(source);
        is_pulled_.push_back(1);
        tips.push_back(corner);
      }
      if (rest_count <= 3) {
        continue;
      }
      triangles_[i] = {rest[0], rest[1], rest[2]};
      sources_[i] = source;
      for (std::size_t k = 3; k < rest_count; ++k) {
        triangles_.push_back({rest[0], rest.at(k - 1), rest.at(k)});
        sources_.push_back(source);
        is_pulled_.push_back(0);
      }
    }
    std::ranges::sort(tips);
    tips.erase(std::ranges::unique(tips).begin(), tips.end());
  }

  // One side for each selected edge that a triangle has.
  void FindStrips(std::span<const Edge> wanted, BudgetVector<Side>& strips) const {
    if (wanted.empty()) {
      return;
    }
    BudgetVector<Edge> edges(context_.memory());
    edges.reserve(wanted.size());
    for (const auto& [a, b] : wanted) {
      if (a < joined_.size() && b < joined_.size() && joined_[a] != joined_[b]) {
        edges.push_back(Sorted(joined_[a], joined_[b]));
      }
    }
    std::ranges::sort(edges);
    edges.erase(std::ranges::unique(edges).begin(), edges.end());
    BudgetVector<std::uint8_t> is_found(edges.size(), 0, context_.memory());
    strips.reserve(edges.size());
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      for (std::uint8_t k = 0; k < 3; ++k) {
        const Side side = SideOf(i, k);
        const auto found = std::ranges::lower_bound(edges, side.edge);
        if (found == edges.end() || *found != side.edge) {
          continue;
        }
        std::uint8_t& is_done = is_found[static_cast<std::size_t>(found - edges.begin())];
        if (is_done == 0) {
          is_done = 1;
          strips.push_back(side);
        }
      }
    }
  }

  // The sides of what is pulled that have no other such triangle beside them.
  void FindOutline(BudgetVector<Side>& outline) const {
    BudgetVector<Side> sides(context_.memory());
    sides.reserve(3 * static_cast<std::size_t>(std::ranges::count(is_pulled_, 1)));
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      for (std::uint8_t k = 0; k < 3 && is_pulled_[i] != 0; ++k) {
        if (const Side side = SideOf(i, k); side.edge[0] != side.edge[1]) {
          sides.push_back(side);
        }
      }
    }
    std::ranges::sort(sides);
    const auto for_each_open = [&sides](const auto& use) {
      for (std::size_t first = 0; first < sides.size();) {
        std::size_t end = first;
        std::ptrdiff_t up = 0;
        while (end < sides.size() && sides[end].edge == sides[first].edge) {
          up += sides[end].goes_up ? 1 : -1;
          ++end;
        }
        // Two that go opposite ways belong together. What remains goes one way.
        for (std::size_t i = first; i < end && up != 0; ++i) {
          if (sides[i].goes_up == (up > 0)) {
            use(sides[i]);
            up += up > 0 ? -1 : 1;
          }
        }
        first = end;
      }
    };
    std::size_t count = 0;
    for_each_open([&count](const Side& /*side*/) { ++count; });
    outline.reserve(count);
    for_each_open([&outline](const Side& side) { outline.push_back(side); });
  }

  // Whether nothing else is joined to this outline.
  bool IsOpen(const BudgetVector<Side>& outline) const {
    for (std::uint32_t i = 0; i < is_pulled_.size(); ++i) {
      for (std::uint8_t k = 0; k < 3 && is_pulled_[i] == 0; ++k) {
        const Edge edge = SideOf(i, k).edge;
        const auto found = std::ranges::lower_bound(outline, edge, {}, &Side::edge);
        if (found != outline.end() && found->edge == edge) {
          return false;
        }
      }
    }
    return !outline.empty();
  }

  // How far each corner goes, by its joined number.
  void FindOffsets(const BudgetVector<Side>& strips) {
    offsets_.assign(vertices_.size(), Vec3d());
    if (pull_.distance != 0) {
      for (std::uint32_t i = 0; i < is_pulled_.size(); ++i) {
        if (is_pulled_[i] != 0) {
          AddNormal(i, {0, 1, 2});
        }
      }
      for (const Side& side : strips) {
        AddNormal(side.triangle, {side.corner, (side.corner + 1U) % 3});
      }
      // How much of the way of a corner is straight up from the triangles around it. Where they
      // bend, it has to go farther.
      BudgetVector<Vec3d> heights(vertices_.size(), {}, context_.memory());
      for (std::uint32_t i = 0; i < is_pulled_.size(); ++i) {
        const Vec3d normal = is_pulled_[i] != 0 ? NormalOf(i) : Vec3d();
        for (std::size_t k = 0; k < 3 && Length(normal) > 0; ++k) {
          const std::uint32_t corner = joined_[triangles_[i].at(k)];
          const double length = Length(offsets_[corner]);
          if (length > 0) {
            const double angle = AngleAt(i, k);
            heights[corner].x += angle * Dot(normal, offsets_[corner]) / length;
            heights[corner].y += angle;
          }
        }
      }
      for (std::size_t i = 0; i < offsets_.size(); ++i) {
        const double length = Length(offsets_[i]);
        if (!(length > 0)) {
          offsets_[i] = {};
          continue;
        }
        // Sharp corners don't go arbitrarily far.
        constexpr double kLeast = 0.3;
        const double height = heights[i].y > 0 ? std::max(heights[i].x / heights[i].y, kLeast) : 1;
        const Vec3d way = offsets_[i] * (pull_.distance / (length * height));
        offsets_[i] = {way.x / pull_.size.x, way.y / pull_.size.y, way.z / pull_.size.z};
      }
    }
    for (Vec3d& offset : offsets_) {
      offset = offset + pull_.move;
    }
    const auto look = [this](std::uint32_t corner) {
      largest_move_ = std::max(largest_move_, Length(offsets_[joined_[corner]]));
    };
    for (std::uint32_t i = 0; i < is_pulled_.size(); ++i) {
      if (is_pulled_[i] != 0) {
        std::ranges::for_each(triangles_[i], look);
      }
    }
    for (const Side& side : strips) {
      std::ranges::for_each(CornersOf(side), look);
    }
  }

  // Zero for a triangle without a surface.
  Vec3d NormalOf(std::uint32_t triangle) const {
    const Triangle& t = triangles_[triangle];
    const Vec3d normal = Cross(Place(t[1]) - Place(t[0]), Place(t[2]) - Place(t[0]));
    const double length = Length(normal);
    return length > 0 ? normal * (1 / length) : Vec3d();
  }

  double AngleAt(std::uint32_t triangle, std::size_t corner) const {
    const Triangle& t = triangles_[triangle];
    const Vec3d here = Place(t.at(corner));
    const Vec3d a = Place(t.at((corner + 1) % 3)) - here;
    const Vec3d b = Place(t.at((corner + 2) % 3)) - here;
    return std::atan2(Length(Cross(a, b)), Dot(a, b));
  }

  void AddNormal(std::uint32_t triangle, std::initializer_list<std::size_t> corners) {
    const Vec3d normal = NormalOf(triangle);
    for (const std::size_t corner : corners) {
      Vec3d& sum = offsets_[joined_[triangles_[triangle].at(corner)]];
      sum = sum + normal * AngleAt(triangle, corner);
    }
  }

  bool GoesBackward() const {
    double sum = 0;
    for (std::uint32_t i = 0; i < is_pulled_.size(); ++i) {
      if (is_pulled_[i] != 0) {
        const Triangle& t = triangles_[i];
        // Without lengths of the mesh, since only the sign counts and it is the same.
        const Vec3d a = ToDouble(vertices_[t[0]]);
        const Vec3d area = Cross(ToDouble(vertices_[t[1]]) - a, ToDouble(vertices_[t[2]]) - a);
        for (const std::uint32_t corner : t) {
          sum += Dot(area, offsets_[joined_[corner]]);
        }
      }
    }
    return sum < 0;
  }

  std::size_t CountToCopy(const BudgetVector<Side>& outline, const BudgetVector<Side>& strips) {
    std::size_t count = 0;
    const auto take = [this, &count](std::uint32_t corner) {
      if (copies_[corner] == kNone) {
        copies_[corner] = 0;
        ++count;
      }
    };
    for (std::uint32_t i = 0; i < is_pulled_.size(); ++i) {
      if (is_pulled_[i] != 0) {
        std::ranges::for_each(triangles_[i], take);
      }
    }
    for (const BudgetVector<Side>* const sides : {&outline, &strips}) {
      for (const Side& side : *sides) {
        std::ranges::for_each(CornersOf(side), take);
      }
    }
    std::ranges::fill(copies_, kNone);
    return count;
  }

  std::uint32_t CopyOf(std::uint32_t vertex) {
    std::uint32_t& copy = copies_[vertex];
    if (copy == kNone) {
      copy = static_cast<std::uint32_t>(vertices_.size());
      const Vec3d place = ToDouble(vertices_[vertex]) + offsets_[joined_[vertex]];
      vertices_.push_back(ToFloat(place));
    }
    return copy;
  }

  // Two triangles from an edge to its copy.
  void AddBand(std::uint32_t a, std::uint32_t b, bool turns) {
    const std::uint32_t far_a = CopyOf(a);
    const std::uint32_t far_b = CopyOf(b);
    triangles_.push_back(turns ? Triangle{a, far_b, b} : Triangle{a, b, far_b});
    triangles_.push_back(turns ? Triangle{a, far_a, far_b} : Triangle{a, far_b, far_a});
    sources_.insert(sources_.end(), 2, TriangleSource());
  }

  Pull pull_;
  OperationContext& context_;
  BudgetVector<Vec3f> vertices_;
  BudgetVector<std::uint32_t> joined_;
  BudgetVector<Triangle> triangles_;
  BudgetVector<TriangleSource> sources_;
  BudgetVector<std::uint8_t> is_pulled_;  // By the triangle, without the new sides.
  BudgetVector<std::uint32_t> copies_;    // By the number of the vertex, once there is one.
  BudgetVector<Vec3d> offsets_;
  double largest_move_ = 0;
};

// Pulls triangles, edges or single corners out of a surface, or pushes them in, with new sides.
class Extrude : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    constexpr double kMost = 1e9;
    constexpr double kSmallestSize = 1e-9;
    static const OperationInfo own_info{
        .id = "extrude",
        .version = 1,
        .name = "Extrude",
        .doing = "Extruding",
        .settings =
            {
                {.id = "move_x", .name = "X", .minimum = -kMost, .maximum = kMost},
                {.id = "move_y", .name = "Y", .minimum = -kMost, .maximum = kMost},
                {.id = "move_z", .name = "Z", .minimum = -kMost, .maximum = kMost},
                {.id = "distance",
                 .name = "Distance",
                 .initial = 1,
                 .minimum = -kMost,
                 .maximum = kMost},
                {.id = "mm_x",
                 .name = "Size of X",
                 .initial = 1,
                 .minimum = kSmallestSize,
                 .maximum = kMost},
                {.id = "mm_y",
                 .name = "Size of Y",
                 .initial = 1,
                 .minimum = kSmallestSize,
                 .maximum = kMost},
                {.id = "mm_z",
                 .name = "Size of Z",
                 .initial = 1,
                 .minimum = kSmallestSize,
                 .maximum = kMost},
                {.id = "tip", .name = "Size of the tip", .initial = 1, .maximum = kMost},
                {.id = "keeps_original", .name = "Keep the original", .is_switch = true},
            },
        .settles = false,
        .needs_selection = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    return Extruder::EstimateBytes(mesh.vertices().size(), mesh.triangles().size());
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    const auto three = [&](std::string_view x, std::string_view y, std::string_view z) {
      return Vec3d{Setting(settings, x), Setting(settings, y), Setting(settings, z)};
    };
    const Pull pull{.move = three("move_x", "move_y", "move_z"),
                    .distance = Setting(settings, "distance"),
                    .size = three("mm_x", "mm_y", "mm_z"),
                    .tip_mm = Setting(settings, "tip"),
                    .keeps_original = Setting(settings, "keeps_original") > 0.5};
    return Extruder(mesh, pull, context).Run(selection);
  }
};

}  // namespace

const MeshOperation& ExtrudeOperation() {
  static const Extrude operation;
  return operation;
}

}  // namespace mulciber
