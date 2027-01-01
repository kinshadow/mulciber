#ifndef MULCIBER_CORE_DOCUMENT_MESH_CHANGE_H_
#define MULCIBER_CORE_DOCUMENT_MESH_CHANGE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "core/document/document.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh_elements.h"
#include "core/geometry/open_shells.h"
#include "core/geometry/vector.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// Between what the user selects and wants in the world, and what mesh operations need. In all of
// these, `world` goes from the mesh to the world.

// By the numbers of the mesh. Shells become triangles.
[[nodiscard]] MeshSelection ForOperation(const MeshElements& elements, const ElementSet& set);
// The other way. What is of another kind is converted.
[[nodiscard]] ElementSet FromOperation(const MeshElements& elements, const MeshSelection& selection,
                                       ElementKind kind);

// For the operation move_vertices. `change` is in the world. What hangs together with the selection
// follows less and less, up to `reach_mm` away. Nothing if the part is flat.
[[nodiscard]] std::optional<OperationSettings> SettingsForMoving(const Matrix4& world,
                                                                 const Matrix4& change,
                                                                 double reach_mm);

// What is pulled out of a mesh when this is selected, with the operation extrude.
struct ToExtrude {
  MeshSelection selection;
  // For vertices without a triangle or an open edge between them.
  bool makes_tips = false;
  // A piece of a surface with nothing beside it, which can become a solid.
  bool is_sheet = false;
  // Edges that already have two triangles. A strip there is a fault.
  std::size_t closed_edges = 0;
  // Where the surface looks there, on average, with length 1. Up if it looks everywhere.
  Vec3d normal = {0, 0, 1};
};
[[nodiscard]] ToExtrude FindToExtrude(const MeshElements& elements, const ElementSet& set,
                                      const Matrix4& world);

struct ExtrudeRequest {
  Vec3d move;               // In the world.
  double own_way_mm = 0;    // Each corner along its own direction, outwards.
  double tip_mm = 1;        // The size of the face that is made around a single corner.
  bool makes_solid = true;  // If it is a sheet.
};
[[nodiscard]] std::optional<OperationSettings> SettingsForExtruding(const Matrix4& world,
                                                                    const ExtrudeRequest& request);

// What becomes flat or straight. The axes are those that are given with it.
enum class LineUp { kPlane, kSameX, kSameY, kSameZ, kLine, kAlongX, kAlongY, kAlongZ };

// Moves every vertex of the selection the shortest way onto a plane or a line through the middle of
// them, for SettingsForMoving(). In the world, along `axes`, whose columns have length 1. kPlane
// and kLine are as near as possible to where the vertices are.
[[nodiscard]] Matrix4 LineUpChange(const MeshElements& elements, const ElementSet& set,
                                   const Matrix4& world, const Matrix4& axes, LineUp line_up);

// An operation with what it needs.
struct MeshJob {
  std::string_view operation;
  MeshSelection selection;  // Empty if the selection has nothing that this can be done with.
  OperationSettings settings;
  // It is for the whole mesh, so that nothing has to be selected.
  bool takes_all = false;
};

// All into one, or only those that are this near to each other.
[[nodiscard]] MeshJob ToMerge(const MeshElements& elements, const ElementSet& set,
                              const Matrix4& world, std::optional<double> within_mm);
// Between open edges, or three or four vertices.
[[nodiscard]] MeshJob ToAddFaces(const MeshElements& elements, const ElementSet& set);
// Each edge into halves, so many times.
[[nodiscard]] MeshJob ToDivide(const MeshElements& elements, const ElementSet& set, int times);

// The edge length in the world for even triangles: what was asked for, unless that would be more
// triangles than can be worked with, or for 0, the one that keeps their number.
[[nodiscard]] double EdgeLengthFor(const MeshElements& elements, const ElementSet& set,
                                   double scale, double wanted_mm);
// Even triangles with edges of this length. `scale` is how large one unit of the mesh is in the
// world.
[[nodiscard]] MeshJob ToRemesh(const Part& part, const MeshElements& elements,
                               const ElementSet& set, double scale, double length_mm,
                               bool keeps_sharp);
// A new surface for the triangles of the selection, or for the whole mesh if nothing is selected.
// Lengths are as in the world.
[[nodiscard]] MeshJob ToRebuild(const MeshElements& elements, const ElementSet& set, double scale,
                                double precision_mm, double gap_mm);

struct AreaSimplifyRequest {
  double kept_share = 0.5;  // Of the selected triangles.
  double most_mm = 0.1;     // The surface moves by no more than this.
};
// Until one of both is reached. `scale` is how large one unit of the mesh is in the world.
[[nodiscard]] MeshJob ToSimplify(const Part& part, const MeshElements& elements,
                                 const ElementSet& set, double scale,
                                 const AreaSimplifyRequest& request);
// `strength` is from 0 to 1. The outline of triangles stays. Of vertices and edges, all move.
[[nodiscard]] MeshJob ToSmooth(const MeshElements& elements, const ElementSet& set,
                               double strength);

// Repairs. They are for what is selected, or for the whole mesh if that is nothing. `scale` is how
// large one unit of the mesh is in the world.

// Joins open edges that are this near to each other.
[[nodiscard]] MeshJob ToStitch(const MeshElements& elements, const ElementSet& set, double scale,
                               double within_mm);

// Flat ones have no new corners. The others go to one in the middle, or go on as the surface around
// them does.
enum class HoleFilling { kFlat, kMiddle, kCurved };
// Only those whose outline isn't longer than this, or all for 0.
[[nodiscard]] MeshJob ToFillHoles(const MeshElements& elements, const ElementSet& set, double scale,
                                  double longest_mm, HoleFilling filling);
// Turns the selected triangles over. Without a selection, those that face the wrong way.
[[nodiscard]] MeshJob ToTurnFaces(const MeshElements& elements, const ElementSet& set);

struct ThickenRequest {
  double thickness_mm = 2;
  bool other_side = false;        // Than the hollow one, or than where `way` goes.
  std::optional<Vec3d> way = {};  // In the world. Straight behind the surface if there is none.
  bool may_cut = false;           // The old surface, where there is no room.
};
// What the operation needs to know for that. Nothing if the part is flat.
[[nodiscard]] std::optional<OperationSettings> ThickenSettings(const Matrix4& world,
                                                               const ThickenRequest& request);
// A second side for surfaces that aren't closed: for the shells of the selection, or all. Nothing
// if the part is flat.
[[nodiscard]] std::optional<MeshJob> ToThicken(const MeshElements& elements, const ElementSet& set,
                                               const Matrix4& world, const ThickenRequest& request);
// For showing where that goes without a way: a place on these shells and the direction there, in
// the world. Nothing if they are closed. May run out of memory.
[[nodiscard]] std::optional<HollowSide> FindHollowSide(const Mesh& mesh,
                                                       std::span<const std::uint32_t> triangles,
                                                       const Matrix4& world, MemoryBudget& memory);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_MESH_CHANGE_H_
