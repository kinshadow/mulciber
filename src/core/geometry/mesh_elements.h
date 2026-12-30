#ifndef MULCIBER_CORE_GEOMETRY_MESH_ELEMENTS_H_
#define MULCIBER_CORE_GEOMETRY_MESH_ELEMENTS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// What can be selected while editing a mesh.
enum class ElementKind { kVertex, kEdge, kTriangle, kShell };

// Some of the elements of a mesh, all of one kind.
class ElementSet {
 public:
  ElementSet() = default;
  ElementSet(ElementKind kind, std::size_t size) : kind_(kind), is_in_(size, 0) {}

  ElementKind kind() const { return kind_; }
  std::size_t size() const { return is_in_.size(); }  // Of the mesh, not of the set.
  std::size_t count() const { return count_; }
  bool empty() const { return count_ == 0; }
  bool Contains(std::size_t element) const { return is_in_[element] != 0; }

  void Set(std::size_t element, bool is_in) {
    if (Contains(element) != is_in) {
      is_in_[element] = is_in ? 1 : 0;
      count_ += is_in ? 1 : static_cast<std::size_t>(-1);
    }
  }
  std::vector<std::uint32_t> Elements() const;  // Sorted.

  friend bool operator==(const ElementSet&, const ElementSet&) = default;

 private:
  ElementKind kind_ = ElementKind::kTriangle;
  std::vector<std::uint8_t> is_in_;  // By the number of the element.
  std::size_t count_ = 0;
};

// Knows the vertices, edges, triangles and shells of a mesh, and which of them belong together.
// Vertices at the same position are one, also if triangles don't share them. Never changes.
class MeshElements {
 public:
  using Edge = std::array<std::uint32_t, 2>;  // Two vertices, the lower number first.

  static constexpr double kSharpDegrees = 30;

  // Takes about as long as checking the mesh. Can be called from any thread.
  explicit MeshElements(MeshPtr mesh);

  const MeshPtr& mesh() const { return mesh_; }
  std::size_t CountOf(ElementKind kind) const;

  // Any vertex of the mesh that is at this place.
  std::uint32_t MeshVertex(std::uint32_t vertex) const { return places_[vertex]; }
  Vec3f Position(std::uint32_t vertex) const { return mesh_->vertices()[places_[vertex]]; }
  std::span<const Triangle> triangles() const { return triangles_; }  // With our vertices.
  std::span<const Edge> edges() const { return edges_; }
  // From each corner of a triangle to the next. kNone if both are at the same place.
  const std::array<std::uint32_t, 3>& EdgesOf(std::uint32_t triangle) const {
    return edges_of_[triangle];
  }
  // Pieces that hang together by edges with exactly two triangles.
  std::uint32_t ShellOf(std::uint32_t triangle) const { return shell_of_[triangle]; }
  // Triangles that share this edge.
  std::size_t TriangleCountOf(std::uint32_t edge) const { return triangle_counts_[edge]; }
  // An outline of something: open, shared by too many, or where the surface bends a lot.
  bool IsSharp(std::uint32_t edge) const { return is_sharp_[edge] != 0; }

  ElementSet None(ElementKind kind) const { return {kind, CountOf(kind)}; }

  // The same place with other elements. Going to smaller ones takes all that belong to it. Going to
  // larger ones takes those that are completely inside, but a shell if any of it is.
  ElementSet Converted(const ElementSet& set, ElementKind kind) const;
  // The triangles that have any of these.
  ElementSet TrianglesTouching(const ElementSet& set) const;

  ElementSet Inverted(const ElementSet& set) const;
  // One step farther, over the vertices. Does nothing to shells, as the next two.
  ElementSet Grown(const ElementSet& set) const;
  ElementSet Shrunk(const ElementSet& set) const;
  // Everything in the shells that it is in.
  ElementSet Connected(const ElementSet& set) const;
  // Sharp edges that follow each other, in both directions, until they meet a corner or the start.
  // Only the edge itself if it isn't sharp.
  std::vector<std::uint32_t> LoopOf(std::uint32_t edge) const;

  static constexpr auto kNone = static_cast<std::uint32_t>(-1);

 private:
  void FindEdges();
  void FindShells();

  MeshPtr mesh_;
  std::vector<std::uint32_t> places_;  // For each of our vertices, one of the mesh.
  std::vector<Triangle> triangles_;
  std::vector<Edge> edges_;  // Sorted.
  std::vector<std::array<std::uint32_t, 3>> edges_of_;
  std::vector<std::uint32_t> triangle_counts_;
  std::vector<std::uint8_t> is_sharp_;
  std::vector<std::uint32_t> shell_of_;
  std::size_t shell_count_ = 0;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_MESH_ELEMENTS_H_
