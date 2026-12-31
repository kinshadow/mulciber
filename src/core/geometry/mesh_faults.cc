#include "core/geometry/mesh_faults.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <numeric>
#include <optional>
#include <utility>

#include "core/geometry/memory_budget.h"
#include "core/geometry/shells.h"
#include "core/geometry/sides.h"

namespace mulciber {
namespace {

using Edge = MeshElements::Edge;

bool HasThreeCorners(const Triangle& t) { return t[0] != t[1] && t[1] != t[2] && t[2] != t[0]; }

// Vertices that belong together.
class VertexGroups {
 public:
  explicit VertexGroups(std::size_t count) : parents_(count) {
    std::iota(parents_.begin(), parents_.end(), 0U);
  }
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

 private:
  std::vector<std::uint32_t> parents_;
};

class FaultFinder {
 public:
  explicit FaultFinder(const MeshElements& elements) : elements_(elements) {}

  std::vector<FaultPlace> Find(const MeshReport& report, std::span<const ShellFacts> shells) {
    if (!report.holes.empty() || !report.crowded_edges.empty()) {
      FindVertices(report);
      AddHoles(report);
      AddCrowded(report);
    }
    if (report.misfacing_edges > 0) {
      AddTriangles(FaultKind::kFlipped, Flipped());
    }
    for (std::uint32_t i = 0; i < shells.size(); ++i) {
      if (shells[i].is_inside_out) {
        places_.push_back(
            {.kind = FaultKind::kInsideOut, .element_kind = ElementKind::kShell, .elements = {i}});
      }
    }
    if (report.duplicate_faces > 0) {
      AddTriangles(FaultKind::kDuplicate, Duplicates());
    }
    if (report.flat_faces > 0) {
      AddTriangles(FaultKind::kFlat, Flat());
    }
    if (report.crossings && !report.crossings->triangles.empty()) {
      std::vector<std::uint32_t> triangles;
      for (const auto& pair : report.crossings->triangles) {
        triangles.insert(triangles.end(), pair.begin(), pair.end());
      }
      SortOut(triangles);
      AddTriangles(FaultKind::kCrossing, triangles, report.crossings->triangles);
    }
    return std::move(places_);
  }

 private:
  static void SortOut(std::vector<std::uint32_t>& numbers) {
    std::ranges::sort(numbers);
    const auto rest = std::ranges::unique(numbers);
    numbers.erase(rest.begin(), rest.end());
  }

  Vec3d Place(std::uint32_t vertex) const { return ToDouble(elements_.Position(vertex)); }

  // Its length is twice the area.
  Vec3d NormalOf(const Triangle& t) const {
    return Cross(Place(t[1]) - Place(t[0]), Place(t[2]) - Place(t[0]));
  }

  // The report has places instead of numbers.
  void FindVertices(const MeshReport& report) {
    const auto want = [this](const Vec3f& point) {
      vertices_.try_emplace({point.x, point.y, point.z}, MeshElements::kNone);
    };
    for (const MeshReport::Hole& hole : report.holes) {
      std::ranges::for_each(hole.outline, want);
    }
    for (const auto& edge : report.crowded_edges) {
      std::ranges::for_each(edge, want);
    }
    for (std::uint32_t i = 0; i < elements_.CountOf(ElementKind::kVertex); ++i) {
      const Vec3f point = elements_.Position(i);
      if (const auto found = vertices_.find({point.x, point.y, point.z});
          found != vertices_.end()) {
        found->second = i;
      }
    }
  }

  std::optional<std::uint32_t> EdgeBetween(const Vec3f& a, const Vec3f& b) const {
    const std::uint32_t from = vertices_.at({a.x, a.y, a.z});
    const std::uint32_t to = vertices_.at({b.x, b.y, b.z});
    const Edge edge = {std::min(from, to), std::max(from, to)};
    const auto found = std::ranges::lower_bound(elements_.edges(), edge);
    if (found == elements_.edges().end() || *found != edge) {
      return std::nullopt;
    }
    return static_cast<std::uint32_t>(found - elements_.edges().begin());
  }

  void AddHoles(const MeshReport& report) {
    // The hole of each edge, to find the triangles beside it.
    std::map<std::uint32_t, std::size_t> holes;
    const std::size_t first = places_.size();
    for (const MeshReport::Hole& hole : report.holes) {
      FaultPlace place;
      const std::size_t count = hole.outline.size() - (hole.is_loop ? 0 : 1);
      for (std::size_t i = 0; i < count; ++i) {
        const auto edge = EdgeBetween(hole.outline[i], hole.outline[(i + 1) % hole.outline.size()]);
        if (edge) {
          place.elements.push_back(*edge);
          holes[*edge] = places_.size();
        }
      }
      if (!place.elements.empty()) {
        SortOut(place.elements);
        places_.push_back(std::move(place));
      }
    }
    // The triangles beside go around the hole the other way than what is missing.
    std::vector<std::optional<Vec3d>> origins(places_.size() - first);
    for (std::uint32_t i = 0; i < elements_.triangles().size(); ++i) {
      for (std::size_t k = 0; k < 3; ++k) {
        const std::uint32_t edge = elements_.EdgesOf(i).at(k);
        if (edge == MeshElements::kNone || elements_.TriangleCountOf(edge) != 1) {
          continue;
        }
        const auto found = holes.find(edge);
        if (found == holes.end()) {
          continue;
        }
        std::optional<Vec3d>& origin = origins[found->second - first];
        const Vec3d from = Place(elements_.triangles()[i].at(k));
        const Vec3d to = Place(elements_.triangles()[i].at((k + 1) % 3));
        if (!origin) {
          origin = from;
        }
        Vec3d& facing = places_[found->second].facing;
        facing = facing - Cross(from - *origin, to - *origin);
      }
    }
  }

  void AddCrowded(const MeshReport& report) {
    std::vector<std::uint32_t> edges;
    for (const auto& [a, b] : report.crowded_edges) {
      if (const auto edge = EdgeBetween(a, b)) {
        edges.push_back(*edge);
      }
    }
    SortOut(edges);
    const std::size_t first = places_.size();
    Add(FaultKind::kCrowdedEdge, ElementKind::kEdge, edges,
        [this](std::uint32_t edge) { return elements_.edges()[edge]; }, {});
    std::map<std::uint32_t, std::size_t> places;
    for (std::size_t i = first; i < places_.size(); ++i) {
      for (const std::uint32_t edge : places_[i].elements) {
        places[edge] = i;
      }
    }
    for (std::uint32_t i = 0; i < elements_.triangles().size(); ++i) {
      for (const std::uint32_t edge : elements_.EdgesOf(i)) {
        if (edge == MeshElements::kNone || elements_.TriangleCountOf(edge) < 3) {
          continue;
        }
        if (const auto found = places.find(edge); found != places.end()) {
          Vec3d& facing = places_[found->second].facing;
          facing = facing + NormalOf(elements_.triangles()[i]);
        }
      }
    }
  }

  void AddTriangles(FaultKind kind, const std::vector<std::uint32_t>& triangles,
                    std::span<const std::array<std::uint32_t, 2>> pairs = {}) {
    const std::size_t first = places_.size();
    Add(
        kind, ElementKind::kTriangle, triangles,
        [this](std::uint32_t triangle) { return elements_.triangles()[triangle]; }, pairs);
    for (std::size_t i = first; i < places_.size(); ++i) {
      Vec3d& facing = places_[i].facing;
      for (const std::uint32_t triangle : places_[i].elements) {
        facing = facing + NormalOf(elements_.triangles()[triangle]);
      }
      if (kind == FaultKind::kFlipped) {
        facing = facing * -1;
      }
    }
  }

  // Those that have a vertex in common become one place. The triangles of `pairs` belong together
  // too.
  template <typename VerticesOf>
  void Add(FaultKind kind, ElementKind element_kind, const std::vector<std::uint32_t>& items,
           const VerticesOf& vertices_of, std::span<const std::array<std::uint32_t, 2>> pairs) {
    if (items.empty()) {
      return;
    }
    VertexGroups groups(elements_.CountOf(ElementKind::kVertex));
    for (const std::uint32_t item : items) {
      const auto vertices = vertices_of(item);
      for (const std::uint32_t vertex : vertices) {
        groups.Join(vertices[0], vertex);
      }
    }
    for (const auto& [a, b] : pairs) {
      groups.Join(elements_.triangles()[a][0], elements_.triangles()[b][0]);
    }
    const std::size_t first = places_.size();
    std::map<std::uint32_t, std::size_t> numbers;
    for (const std::uint32_t item : items) {
      const auto [found, is_new] =
          numbers.try_emplace(groups.Find(vertices_of(item)[0]), places_.size());
      if (is_new) {
        places_.push_back({.kind = kind, .element_kind = element_kind, .elements = {}});
      }
      places_[found->second].elements.push_back(item);
    }
    std::ranges::stable_sort(places_.begin() + static_cast<std::ptrdiff_t>(first), places_.end(),
                             std::ranges::greater(),
                             [](const FaultPlace& place) { return place.elements.size(); });
  }

  // Those that must be turned so that each shell faces one way: to the outside, or else as most of
  // it does.
  std::vector<std::uint32_t> Flipped() const {
    std::vector<Triangle> triangles;
    std::vector<std::uint32_t> numbers;
    for (std::uint32_t i = 0; i < elements_.triangles().size(); ++i) {
      if (HasThreeCorners(elements_.triangles()[i])) {
        triangles.push_back(elements_.triangles()[i]);
        numbers.push_back(i);
      }
    }
    std::vector<Vec3f> vertices;
    vertices.reserve(elements_.CountOf(ElementKind::kVertex));
    for (std::uint32_t i = 0; i < elements_.CountOf(ElementKind::kVertex); ++i) {
      vertices.push_back(elements_.Position(i));
    }
    MemoryBudget memory;
    const SideTable table(triangles, vertices.size(), memory);
    const Shells found = FindShells(vertices, triangles, table.Across(memory), memory, [] {});
    std::vector<std::uint32_t> result;
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      const Shells::Shell& shell = found.shells[found.numbers[i]];
      if (shell.is_even) {
        continue;
      }
      const bool turns_rest = shell.is_closed && shell.around == Shells::kNone
                                  ? shell.volume_mm3 < 0
                                  : shell.turned_area_mm2 > shell.area_mm2 / 2;
      // One without two sides can't be made even, so all of it is the fault.
      if (shell.is_one_sided || (found.is_turned[i] != 0) != turns_rest) {
        result.push_back(numbers[i]);
      }
    }
    return result;
  }

  // All but the first of those with the same corners.
  std::vector<std::uint32_t> Duplicates() const {
    std::vector<std::array<std::uint32_t, 4>> faces;  // The last is the number.
    faces.reserve(elements_.triangles().size());
    for (std::uint32_t i = 0; i < elements_.triangles().size(); ++i) {
      Triangle corners = elements_.triangles()[i];
      if (HasThreeCorners(corners)) {
        std::ranges::sort(corners);
        faces.push_back({corners[0], corners[1], corners[2], i});
      }
    }
    std::ranges::sort(faces);
    std::vector<std::uint32_t> result;
    for (std::size_t i = 1; i < faces.size(); ++i) {
      if (std::equal(faces[i].begin(), faces[i].begin() + 3, faces[i - 1].begin())) {
        result.push_back(faces[i][3]);
      }
    }
    std::ranges::sort(result);
    return result;
  }

  std::vector<std::uint32_t> Flat() const {
    std::vector<std::uint32_t> result;
    for (std::uint32_t i = 0; i < elements_.triangles().size(); ++i) {
      if (NormalOf(elements_.triangles()[i]) == Vec3d{}) {
        result.push_back(i);
      }
    }
    return result;
  }

  const MeshElements& elements_;
  std::map<std::array<float, 3>, std::uint32_t> vertices_;  // Only those that are needed.
  std::vector<FaultPlace> places_;
};

}  // namespace

std::vector<FaultPlace> FindFaults(const MeshElements& elements, const MeshReport& report,
                                   std::span<const ShellFacts> shells) {
  return FaultFinder(elements).Find(report, shells);
}

}  // namespace mulciber
