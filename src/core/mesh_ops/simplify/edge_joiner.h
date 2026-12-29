#ifndef MULCIBER_CORE_MESH_OPS_SIMPLIFY_EDGE_JOINER_H_
#define MULCIBER_CORE_MESH_OPS_SIMPLIFY_EDGE_JOINER_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/nearest.h"
#include "core/geometry/surface_finder.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// Takes vertices out of a mesh one at a time, by moving each onto a neighbor. Those that stay don't
// move. Every vertex that is gone is remembered with the triangle nearest to it, so it is known at
// each step how far the surface is from where it was. The number of triangles at each edge never
// changes, so what is closed stays closed.
class EdgeJoiner {
 public:
  // How far the surface may move from each vertex. Those with 0 stay, and so do those with edges
  // that are already wrong. `old` is the surface of `mesh`. All of them must outlive this.
  EdgeJoiner(const Mesh& mesh, const SurfaceFinder& old, std::span<const float> allowed_mm,
             OperationContext& context);

  static std::uint64_t EstimateBytes(std::size_t vertex_count, std::size_t triangle_count);
  // What is needed besides while it reduces.
  static std::uint64_t EstimateWorkBytes(std::size_t vertex_count);

  // Takes out what it can while the old and the new surface are about no farther than `most_mm`
  // from each other, and there are more triangles than `target`. Can be called again with a larger
  // limit. The progress goes from `start` to `end`.
  void Reduce(double most_mm, std::size_t target, double start, double end);

  std::size_t triangle_count() const { return triangle_count_; }
  // In the order of the mesh, with their old numbers. A triangle that was changed still lies about
  // where it was.
  void Finish(BudgetVector<Triangle>& triangles, BudgetVector<TriangleSource>& sources) const;

 private:
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();
  static constexpr double kNever = std::numeric_limits<double>::infinity();

  // The sum of squared distances to planes, by area. Symmetric, so only one half.
  struct Quadric {
    std::array<double, 10> values = {};
    void AddPlane(const Vec3d& normal, const Vec3d& point, double weight);
    void Add(const Quadric& other);
    double At(const Vec3d& p) const;
  };

  // Works on some of the vertices.
  class Worker;

  void FindBorders();
  void AddQuadrics();
  // Adds places inside triangles that are much larger than most.
  void AddPlacesInside();
  // A vertex, or with higher numbers one of the places inside.
  Vec3d GonePlace(std::uint32_t gone) const {
    return gone < vertices_.size() ? Place(gone) : ToDouble(inside_[gone - vertices_.size()]);
  }
  double AllowedAt(std::uint32_t gone) const {
    return gone < vertices_.size() ? allowed_[gone] : inside_allowed_[gone - vertices_.size()];
  }

  Vec3d Place(std::uint32_t vertex) const { return ToDouble(vertices_[vertex]) - middle_; }
  // Divides the vertices that are left into blocks of nearby ones, and works on many of them at
  // the same time. Those at the borders of the blocks are left out, so that no two threads come
  // near each other. The blocks don't depend on the number of threads, and so the result doesn't.
  // With another `share` for the first part of each division, the borders are elsewhere.
  void ReduceBlocks(double most_mm, std::size_t target, double share);
  void ReportAreas();

  std::span<const Vec3f> vertices_;
  std::span<const Triangle> originals_;
  const SurfaceFinder& old_;
  std::span<const float> allowed_;
  OperationContext& context_;
  Vec3d middle_;
  std::size_t triangle_count_ = 0;

  BudgetVector<Triangle> triangles_;  // The first corner is kNone if it is gone.
  // A list for each vertex of the corners there, by triangle * 3 + corner.
  BudgetVector<std::uint32_t> first_corner_;
  BudgetVector<std::uint32_t> next_corner_;
  // Seen like vertices that are gone, so that the inside of large triangles stays near too.
  BudgetVector<Vec3f> inside_;  // From the middle.
  BudgetVector<float> inside_allowed_;
  // A list for each triangle of the vertices that are gone and nearest to it.
  BudgetVector<std::uint32_t> first_gone_;
  BudgetVector<std::uint32_t> next_gone_;
  BudgetVector<std::uint8_t> is_fixed_;
  BudgetVector<std::uint8_t> is_on_border_;
  BudgetVector<std::uint8_t> has_twin_;  // Other surfaces touch it.
  // For the border edge that begins at the vertex, how far it is from the old border.
  BudgetVector<float> border_moved_;
  BudgetVector<Quadric> quadrics_;
  BudgetVector<std::uint32_t> versions_;
  BudgetVector<float> needed_;          // The limit has to be at least this to remove it.
  BudgetVector<std::uint32_t> blocks_;  // Which one each vertex is in, while there are any.
  double edge_length_ = 0;              // About what one had at first.
  std::vector<std::uint32_t> area_;     // Triangles that were changed last.
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_SIMPLIFY_EDGE_JOINER_H_
