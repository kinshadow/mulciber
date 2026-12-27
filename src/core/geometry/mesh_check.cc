#include "core/geometry/mesh_check.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "core/geometry/joined_vertices.h"

namespace mulciber {
namespace {

// Items in groups by a vertex. Much faster than sorting them all.
template <typename Item>
class ByVertex {
 public:
  // `for_each` calls its argument with a vertex and an item, for all items. It is used twice.
  template <typename ForEach>
  ByVertex(std::size_t vertex_count, ForEach for_each) : starts_(vertex_count + 1) {
    for_each([this](std::uint32_t vertex, const Item&) { ++starts_[vertex + 1]; });
    for (std::size_t i = 0; i < vertex_count; ++i) {
      starts_[i + 1] += starts_[i];
    }
    items_.resize(starts_.back());
    std::vector<std::size_t> next(starts_.begin(), starts_.end() - 1);
    for_each([&](std::uint32_t vertex, const Item& item) { items_[next[vertex]++] = item; });
  }

  std::span<Item> At(std::size_t vertex) {
    return std::span(items_).subspan(starts_[vertex], starts_[vertex + 1] - starts_[vertex]);
  }

 private:
  std::vector<std::size_t> starts_;
  std::vector<Item> items_;
};

using Edge = std::array<std::uint32_t, 2>;

// Follows edges from vertex to vertex, and takes out a hole whenever the way comes back to itself.
// So holes that touch at a corner are told apart.
class HoleFinder {
 public:
  HoleFinder(std::span<const Edge> edges, std::span<const Vec3f> vertices)
      : vertices_(vertices), edges_(edges), used_(edges.size()) {
    for (std::size_t i = 0; i < edges.size(); ++i) {
      edges_at_[edges[i][0]].push_back(i);
      edges_at_[edges[i][1]].push_back(i);
    }
  }

  std::vector<MeshReport::Hole> Find() {
    // A line that doesn't close must be followed from one of its ends.
    for (const bool only_ends : {true, false}) {
      for (const Edge& edge : edges_) {
        for (const std::uint32_t vertex : edge) {
          if (!only_ends || edges_at_[vertex].size() % 2 == 1) {
            Follow(vertex);
          }
        }
      }
    }
    std::ranges::stable_sort(holes_, std::ranges::greater(), &MeshReport::Hole::LengthMm);
    return std::move(holes_);
  }

 private:
  void Follow(std::uint32_t vertex) {
    std::vector<std::uint32_t> path = {vertex};
    std::unordered_map<std::uint32_t, std::size_t> places = {{vertex, 0}};
    while (const auto next = TakeEdge(path.back())) {
      const auto [place, is_new] = places.try_emplace(*next, path.size());
      if (is_new) {
        path.push_back(*next);
        continue;
      }
      const std::size_t start = place->second;
      Add(std::span(path).subspan(start), true);
      for (std::size_t i = start + 1; i < path.size(); ++i) {
        places.erase(path[i]);
      }
      path.resize(start + 1);
    }
    if (path.size() > 1) {
      Add(path, false);
    }
  }

  // The other end of an edge at this vertex that wasn't used yet, or nothing.
  std::optional<std::uint32_t> TakeEdge(std::uint32_t vertex) {
    std::vector<std::size_t>& edges = edges_at_[vertex];
    while (!edges.empty()) {
      const std::size_t edge = edges.back();
      edges.pop_back();
      if (!used_[edge]) {
        used_[edge] = true;
        return edges_[edge][0] == vertex ? edges_[edge][1] : edges_[edge][0];
      }
    }
    return std::nullopt;
  }

  void Add(std::span<const std::uint32_t> path, bool is_loop) {
    MeshReport::Hole hole;
    hole.is_loop = is_loop;
    hole.outline.reserve(path.size());
    for (const std::uint32_t vertex : path) {
      hole.outline.push_back(vertices_[vertex]);
    }
    holes_.push_back(std::move(hole));
  }

  std::span<const Vec3f> vertices_;
  std::span<const Edge> edges_;
  std::vector<bool> used_;
  std::unordered_map<std::uint32_t, std::vector<std::size_t>> edges_at_;
  std::vector<MeshReport::Hole> holes_;
};

// Finds edges that don't have exactly one face on each side. Returns those with only one face.
std::vector<Edge> CheckEdges(std::span<const Triangle> faces, std::span<const Vec3f> vertices,
                             MeshReport& report) {
  // An edge is listed at its lower vertex.
  struct Use {
    std::uint32_t other = 0;
    bool is_upward = false;  // The face goes along it from the lower vertex.
  };
  ByVertex<Use> uses(vertices.size(), [&faces](auto add) {
    for (const Triangle& face : faces) {
      for (std::size_t i = 0; i < 3; ++i) {
        const std::uint32_t from = face[i];
        const std::uint32_t to = face[(i + 1) % 3];
        add(std::min(from, to), Use{std::max(from, to), from < to});
      }
    }
  });
  std::vector<Edge> open;
  for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex) {
    std::span<Use> rest = uses.At(vertex);
    std::ranges::sort(rest, {}, &Use::other);
    while (!rest.empty()) {
      const std::uint32_t other = rest.front().other;
      std::size_t count = 0;
      std::size_t upward = 0;
      for (; count < rest.size() && rest[count].other == other; ++count) {
        upward += rest[count].is_upward ? 1U : 0U;
      }
      rest = rest.subspan(count);
      if (count == 1) {
        open.push_back({static_cast<std::uint32_t>(vertex), other});
      } else if (count > 2) {
        report.crowded_edges.push_back({vertices[vertex], vertices[other]});
      } else if (upward != 1) {
        ++report.misfacing_edges;
      }
    }
  }
  return open;
}

// Whether each edge has one triangle on each side, if only corners with the same number are joined.
bool IsClosedByNumbers(const Mesh& mesh) {
  if (std::ranges::any_of(mesh.triangles(), [](const Triangle& t) {
        return t[0] == t[1] || t[1] == t[2] || t[2] == t[0];
      })) {
    return false;
  }
  MeshReport report;
  return CheckEdges(mesh.triangles(), mesh.vertices(), report).empty() &&
         report.crowded_edges.empty() && report.misfacing_edges == 0;
}

// Faces with the same corners as another one, which face the same way as it or in any case.
struct Duplicates {
  std::size_t all = 0;
  std::size_t same_way = 0;
};

Duplicates CountDuplicates(std::span<const Triangle> faces, std::size_t vertex_count) {
  using Pair = std::tuple<std::uint32_t, std::uint32_t, bool>;
  ByVertex<Pair> others(vertex_count, [&faces](auto add) {
    for (Triangle face : faces) {
      std::ranges::rotate(face, std::ranges::min_element(face));
      const bool is_ordered = face[1] < face[2];
      add(face[0], Pair(std::min(face[1], face[2]), std::max(face[1], face[2]), is_ordered));
    }
  });
  Duplicates count;
  for (std::size_t vertex = 0; vertex < vertex_count; ++vertex) {
    const std::span<Pair> pairs = others.At(vertex);
    std::ranges::sort(pairs);
    for (std::size_t i = 1; i < pairs.size(); ++i) {
      const auto& [b, c, is_ordered] = pairs[i];
      const auto& [last_b, last_c, was_ordered] = pairs[i - 1];
      if (b == last_b && c == last_c) {
        ++count.all;
        count.same_way += is_ordered == was_ordered ? 1U : 0U;
      }
    }
  }
  return count;
}

}  // namespace

double MeshReport::Hole::LengthMm() const {
  double length = is_loop ? Length(ToDouble(outline.back()) - ToDouble(outline.front())) : 0;
  for (std::size_t i = 1; i < outline.size(); ++i) {
    length += Length(ToDouble(outline[i]) - ToDouble(outline[i - 1]));
  }
  return length;
}

MeshReport CheckMesh(const Mesh& mesh) {
  MeshReport report;
  const std::span<const Vec3f> vertices = mesh.vertices();
  const std::vector<std::uint32_t> joined = JoinVertices(vertices);

  std::vector<Triangle> faces;
  faces.reserve(mesh.triangles().size());
  double volume = 0;
  const Vec3d middle = mesh.bounds().center();
  for (const Triangle& triangle : mesh.triangles()) {
    const Triangle face = {joined[triangle[0]], joined[triangle[1]], joined[triangle[2]]};
    if (face[0] == face[1] || face[1] == face[2] || face[2] == face[0]) {
      // Its two sides lie on each other, so without it the faces beside it are still joined.
      ++report.flat_faces;
      continue;
    }
    const Vec3d a = ToDouble(vertices[face[0]]) - middle;
    const Vec3d b = ToDouble(vertices[face[1]]) - middle;
    const Vec3d c = ToDouble(vertices[face[2]]) - middle;
    if (Cross(b - a, c - a) == Vec3d{}) {
      ++report.flat_faces;
    }
    volume += Dot(a, Cross(b, c));
    faces.push_back(face);
  }

  const std::vector<Edge> open = CheckEdges(faces, vertices, report);
  const Duplicates duplicates = CountDuplicates(faces, vertices.size());
  report.duplicate_faces = duplicates.all;
  if (!report.crowded_edges.empty() && open.empty() && duplicates.same_way == 0 &&
      IsClosedByNumbers(mesh)) {
    // Then faces that lie on each other belong to solids that touch there.
    report.crowded_edges.clear();
    report.misfacing_edges = 0;
    report.duplicate_faces = 0;
  }
  report.holes = HoleFinder(open, vertices).Find();
  report.is_inside_out = report.is_solid() && volume < 0;
  return report;
}

}  // namespace mulciber
