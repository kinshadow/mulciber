#include "core/geometry/mesh_elements.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <numeric>
#include <utility>

#include "core/geometry/joined_vertices.h"

namespace mulciber {
namespace {

// Of length 1, or 0 if the triangle has no area.
Vec3d NormalOf(const Mesh& mesh, std::uint32_t triangle) {
  const Triangle& corners = mesh.triangles()[triangle];
  const Vec3d start = ToDouble(mesh.vertices()[corners[0]]);
  const Vec3d across = Cross(ToDouble(mesh.vertices()[corners[1]]) - start,
                             ToDouble(mesh.vertices()[corners[2]]) - start);
  const double length = Length(across);
  return length > 0 ? across * (1 / length) : Vec3d();
}

}  // namespace

std::vector<std::uint32_t> ElementSet::Elements() const {
  std::vector<std::uint32_t> result;
  result.reserve(count_);
  for (std::size_t i = 0; i < is_in_.size(); ++i) {
    if (is_in_[i] != 0) {
      result.push_back(static_cast<std::uint32_t>(i));
    }
  }
  return result;
}

MeshElements::MeshElements(MeshPtr mesh) : mesh_(std::move(mesh)) {
  const std::vector<std::uint32_t> joined = JoinVertices(mesh_->vertices());
  // Vertices without a triangle can't be seen, so they aren't there.
  std::vector<std::uint32_t> numbers(joined.size(), kNone);
  triangles_.reserve(mesh_->triangles().size());
  for (const Triangle& triangle : mesh_->triangles()) {
    Triangle& corners = triangles_.emplace_back();
    for (std::size_t i = 0; i < corners.size(); ++i) {
      std::uint32_t& number = numbers[joined[triangle.at(i)]];
      if (number == kNone) {
        number = static_cast<std::uint32_t>(places_.size());
        places_.push_back(joined[triangle.at(i)]);
      }
      corners.at(i) = number;
    }
  }
  FindEdges();
  FindShells();
}

void MeshElements::FindEdges() {
  struct Side {
    std::uint32_t other = 0;   // The higher vertex.
    std::uint32_t number = 0;  // 3 * triangle + corner.
  };
  // Put in groups by the lower vertex first, which is quicker than sorting everything.
  std::vector<std::uint32_t> starts(places_.size() + 1, 0);
  const auto for_each_side = [this](auto visit) {
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      for (std::uint32_t k = 0; k < 3; ++k) {
        const std::uint32_t a = triangles_[i].at(k);
        const std::uint32_t b = triangles_[i].at((k + 1) % 3);
        if (a != b) {
          visit(std::min(a, b), Side{std::max(a, b), (3 * i) + k});
        }
      }
    }
  };
  for_each_side([&starts](std::uint32_t low, const Side&) { ++starts[low + 1]; });
  std::partial_sum(starts.begin(), starts.end(), starts.begin());
  std::vector<Side> sides(starts.back());
  std::vector<std::uint32_t> next(starts.begin(), starts.end() - 1);
  for_each_side([&](std::uint32_t low, const Side& side) { sides[next[low]++] = side; });

  const double least_cosine = std::cos(kSharpDegrees * std::numbers::pi / 180);
  edges_of_.assign(triangles_.size(), {kNone, kNone, kNone});
  edges_.reserve(sides.size() / 2);
  triangle_counts_.reserve(sides.size() / 2);
  is_sharp_.reserve(sides.size() / 2);
  for (std::uint32_t low = 0; low < places_.size(); ++low) {
    const std::span<Side> group =
        std::span(sides).subspan(starts[low], starts[low + 1] - starts[low]);
    std::ranges::sort(group, {}, [](const Side& s) { return std::pair(s.other, s.number); });
    for (std::size_t i = 0; i < group.size();) {
      const auto edge = static_cast<std::uint32_t>(edges_.size());
      std::size_t count = 0;
      while (i + count < group.size() && group[i + count].other == group[i].other) {
        const std::uint32_t side = group[i + count].number;
        edges_of_[side / 3].at(side % 3) = edge;
        ++count;
      }
      edges_.push_back({low, group[i].other});
      triangle_counts_.push_back(static_cast<std::uint32_t>(count));
      bool is_sharp = count != 2;
      if (count == 2) {
        const std::uint32_t first = group[i].number;
        const std::uint32_t second = group[i + 1].number;
        // Both go along it in the same direction if they face opposite ways.
        const bool is_turned =
            triangles_[first / 3].at(first % 3) == triangles_[second / 3].at(second % 3);
        const Vec3d a = NormalOf(*mesh_, first / 3);
        const Vec3d b = NormalOf(*mesh_, second / 3);
        is_sharp =
            Length(a) > 0 && Length(b) > 0 && Dot(a, b) * (is_turned ? -1 : 1) < least_cosine;
      }
      is_sharp_.push_back(is_sharp ? 1 : 0);
      i += count;
    }
  }
}

void MeshElements::FindShells() {
  // Each triangle points to another one of its shell, or to itself.
  std::vector<std::uint32_t> parents(triangles_.size());
  std::iota(parents.begin(), parents.end(), 0U);
  const auto find = [&parents](std::uint32_t triangle) {
    while (parents[triangle] != triangle) {
      parents[triangle] = parents[parents[triangle]];
      triangle = parents[triangle];
    }
    return triangle;
  };
  std::vector<std::uint32_t> first_of(edges_.size(), kNone);
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    for (const std::uint32_t edge : edges_of_[i]) {
      if (edge == kNone || triangle_counts_[edge] != 2) {
        continue;
      }
      if (first_of[edge] == kNone) {
        first_of[edge] = i;
      } else {
        const std::uint32_t a = find(first_of[edge]);
        const std::uint32_t b = find(i);
        parents[std::max(a, b)] = std::min(a, b);
      }
    }
  }
  shell_of_.resize(triangles_.size());
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    // The root is the lowest one, so it has its number already.
    const std::uint32_t root = find(i);
    shell_of_[i] = root == i ? static_cast<std::uint32_t>(shell_count_++) : shell_of_[root];
  }
}

std::size_t MeshElements::CountOf(ElementKind kind) const {
  switch (kind) {
    case ElementKind::kVertex:
      return places_.size();
    case ElementKind::kEdge:
      return edges_.size();
    case ElementKind::kTriangle:
      return triangles_.size();
    case ElementKind::kShell:
      return shell_count_;
  }
  return 0;
}

ElementSet MeshElements::TrianglesTouching(const ElementSet& set) const {
  if (set.kind() == ElementKind::kTriangle) {
    return set;
  }
  ElementSet result = None(ElementKind::kTriangle);
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    bool touches = false;
    if (set.kind() == ElementKind::kShell) {
      touches = set.Contains(shell_of_[i]);
    } else if (set.kind() == ElementKind::kVertex) {
      touches = std::ranges::any_of(triangles_[i],
                                    [&set](std::uint32_t vertex) { return set.Contains(vertex); });
    } else {
      touches = std::ranges::any_of(
          edges_of_[i], [&set](std::uint32_t edge) { return edge != kNone && set.Contains(edge); });
    }
    result.Set(i, touches);
  }
  return result;
}

ElementSet MeshElements::Converted(const ElementSet& set, ElementKind kind) const {
  if (kind == set.kind()) {
    return set;
  }
  ElementSet result = None(kind);
  if (kind == ElementKind::kShell) {
    const ElementSet touching = TrianglesTouching(set);
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      if (touching.Contains(i)) {
        result.Set(shell_of_[i], true);
      }
    }
    return result;
  }
  if (set.kind() == ElementKind::kShell) {
    return Converted(TrianglesTouching(set), kind);
  }
  if (set.kind() == ElementKind::kTriangle) {
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      if (!set.Contains(i)) {
        continue;
      }
      for (const std::uint32_t element :
           kind == ElementKind::kVertex ? triangles_[i] : edges_of_[i]) {
        if (element != kNone) {
          result.Set(element, true);
        }
      }
    }
  } else if (kind == ElementKind::kTriangle) {
    const bool is_edges = set.kind() == ElementKind::kEdge;
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      result.Set(i, std::ranges::all_of(is_edges ? edges_of_[i] : triangles_[i],
                                        [&set](std::uint32_t element) {
                                          return element != kNone && set.Contains(element);
                                        }));
    }
  } else {
    for (std::uint32_t i = 0; i < edges_.size(); ++i) {
      const auto [a, b] = edges_[i];
      if (kind == ElementKind::kEdge) {
        result.Set(i, set.Contains(a) && set.Contains(b));
      } else if (set.Contains(i)) {
        result.Set(a, true);
        result.Set(b, true);
      }
    }
  }
  return result;
}

ElementSet MeshElements::Inverted(const ElementSet& set) const {
  ElementSet result = set;
  for (std::size_t i = 0; i < set.size(); ++i) {
    result.Set(i, !set.Contains(i));
  }
  return result;
}

ElementSet MeshElements::Grown(const ElementSet& set) const {
  if (set.kind() == ElementKind::kShell) {
    return set;
  }
  const ElementSet vertices = Converted(set, ElementKind::kVertex);
  if (set.kind() == ElementKind::kTriangle) {
    return TrianglesTouching(vertices);
  }
  ElementSet result = set;
  for (std::uint32_t i = 0; i < edges_.size(); ++i) {
    const auto [a, b] = edges_[i];
    if (vertices.Contains(a) || vertices.Contains(b)) {
      if (set.kind() == ElementKind::kEdge) {
        result.Set(i, true);
      } else {
        result.Set(a, true);
        result.Set(b, true);
      }
    }
  }
  return result;
}

ElementSet MeshElements::Shrunk(const ElementSet& set) const {
  // What is around grows into it.
  return set.kind() == ElementKind::kShell ? set : Inverted(Grown(Inverted(set)));
}

ElementSet MeshElements::Connected(const ElementSet& set) const {
  return Converted(Converted(set, ElementKind::kShell), set.kind());
}

std::vector<std::uint32_t> MeshElements::LoopOf(std::uint32_t edge) const {
  if (!IsSharp(edge)) {
    return {edge};
  }
  // Open edges end at a corner of the outline of something else only if they can't go on.
  const bool is_open = TriangleCountOf(edge) == 1;
  const auto is_alike = [&](std::uint32_t other) {
    return IsSharp(other) && (TriangleCountOf(other) == 1) == is_open;
  };
  std::multimap<std::uint32_t, std::uint32_t> at_vertex;
  for (std::uint32_t i = 0; i < edges_.size(); ++i) {
    if (is_alike(i)) {
      at_vertex.emplace(edges_[i][0], i);
      at_vertex.emplace(edges_[i][1], i);
    }
  }
  std::vector<std::uint32_t> result = {edge};
  for (const std::uint32_t end : edges_[edge]) {
    std::uint32_t vertex = end;
    std::uint32_t last = edge;
    while (at_vertex.count(vertex) == 2) {
      const auto first = at_vertex.lower_bound(vertex);
      const std::uint32_t next = first->second == last ? std::next(first)->second : first->second;
      if (next == edge) {
        std::ranges::sort(result);
        return result;  // Once around.
      }
      result.push_back(next);
      vertex = edges_[next][0] == vertex ? edges_[next][1] : edges_[next][0];
      last = next;
    }
  }
  std::ranges::sort(result);
  return result;
}

}  // namespace mulciber
