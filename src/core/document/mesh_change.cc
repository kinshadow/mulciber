#include "core/document/mesh_change.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "core/document/simplify_objects.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/sides.h"
#include "core/geometry/surface_fit.h"

namespace mulciber {
namespace {

// How long one unit along each axis of the mesh is in the world.
Vec3d SizeOfUnits(const Matrix4& world) {
  return {Length(world.TransformVector({1, 0, 0})), Length(world.TransformVector({0, 1, 0})),
          Length(world.TransformVector({0, 0, 1}))};
}

void AddSizes(OperationSettings& settings, const Matrix4& world) {
  const Vec3d size = SizeOfUnits(world);
  settings["mm_x"] = size.x;
  settings["mm_y"] = size.y;
  settings["mm_z"] = size.z;
}

// Twice its area long, and outwards. `turns` for a world that is mirrored.
Vec3d AreaOf(const MeshElements& elements, std::uint32_t triangle, const Matrix4& world,
             bool turns) {
  const Triangle& t = elements.triangles()[triangle];
  const auto place = [&](std::size_t corner) {
    return world.TransformPoint(ToDouble(elements.Position(t.at(corner))));
  };
  const Vec3d a = place(0);
  return Cross(place(1) - a, place(2) - a) * (turns ? -1 : 1);
}

bool IsMirrored(const Matrix4& world) {
  return Dot(Cross(world.TransformVector({1, 0, 0}), world.TransformVector({0, 1, 0})),
             world.TransformVector({0, 0, 1})) < 0;
}

// Every edge of the outline has nothing on its other side, and there is one.
bool IsSheet(const MeshElements& elements, const ElementSet& triangles) {
  std::vector<std::uint32_t> counts(elements.edges().size(), 0);
  for (std::uint32_t i = 0; i < triangles.size(); ++i) {
    if (triangles.Contains(i)) {
      for (const std::uint32_t edge : elements.EdgesOf(i)) {
        if (edge != MeshElements::kNone) {
          ++counts[edge];
        }
      }
    }
  }
  bool has_outline = false;
  for (std::uint32_t i = 0; i < counts.size(); ++i) {
    if (counts[i] == 1) {
      has_outline = true;
      if (elements.TriangleCountOf(i) != 1) {
        return false;
      }
    }
  }
  return has_outline;
}

}  // namespace

MeshSelection ForOperation(const MeshElements& elements, const ElementSet& set) {
  switch (set.kind()) {
    case ElementKind::kVertex: {
      MeshSelection result{.vertices = set.Elements()};
      for (std::uint32_t& vertex : result.vertices) {
        vertex = elements.MeshVertex(vertex);
      }
      return result;
    }
    case ElementKind::kEdge: {
      MeshSelection result;
      result.edges.reserve(set.count());
      for (const std::uint32_t edge : set.Elements()) {
        const auto& [a, b] = elements.edges()[edge];
        result.edges.push_back({elements.MeshVertex(a), elements.MeshVertex(b)});
      }
      return result;
    }
    default:
      return {.triangles = elements.Converted(set, ElementKind::kTriangle).Elements()};
  }
}

ElementSet FromOperation(const MeshElements& elements, const MeshSelection& selection,
                         ElementKind kind) {
  if (!selection.triangles.empty()) {
    ElementSet triangles = elements.None(ElementKind::kTriangle);
    for (const std::uint32_t triangle : selection.triangles) {
      if (triangle < triangles.size()) {
        triangles.Set(triangle, true);
      }
    }
    return elements.Converted(triangles, kind);
  }
  // The mesh may have several vertices for one of ours.
  std::vector<std::uint32_t> ours(elements.mesh()->vertices().size(), MeshElements::kNone);
  for (std::size_t i = 0; i < elements.triangles().size(); ++i) {
    for (std::size_t k = 0; k < 3; ++k) {
      ours[elements.mesh()->triangles()[i].at(k)] = elements.triangles()[i].at(k);
    }
  }
  const auto our = [&ours](std::uint32_t vertex) {
    return vertex < ours.size() ? ours[vertex] : MeshElements::kNone;
  };
  if (!selection.edges.empty()) {
    ElementSet edges = elements.None(ElementKind::kEdge);
    for (const auto& [a, b] : selection.edges) {
      const MeshElements::Edge edge = {std::min(our(a), our(b)), std::max(our(a), our(b))};
      const auto found = std::ranges::lower_bound(elements.edges(), edge);
      if (found != elements.edges().end() && *found == edge) {
        edges.Set(static_cast<std::size_t>(found - elements.edges().begin()), true);
      }
    }
    return elements.Converted(edges, kind);
  }
  ElementSet vertices = elements.None(ElementKind::kVertex);
  for (const std::uint32_t vertex : selection.vertices) {
    if (our(vertex) != MeshElements::kNone) {
      vertices.Set(our(vertex), true);
    }
  }
  return elements.Converted(vertices, kind);
}

std::optional<OperationSettings> SettingsForMoving(const Matrix4& world, const Matrix4& change,
                                                   double reach_mm) {
  const auto to_mesh = world.Inverse();
  if (!to_mesh) {
    return std::nullopt;
  }
  const Matrix4 matrix = *to_mesh * change * world;
  OperationSettings result = {{"x_from_x", matrix.at(0, 0)},
                              {"x_from_y", matrix.at(0, 1)},
                              {"x_from_z", matrix.at(0, 2)},
                              {"move_x", matrix.at(0, 3)},
                              {"y_from_x", matrix.at(1, 0)},
                              {"y_from_y", matrix.at(1, 1)},
                              {"y_from_z", matrix.at(1, 2)},
                              {"move_y", matrix.at(1, 3)},
                              {"z_from_x", matrix.at(2, 0)},
                              {"z_from_y", matrix.at(2, 1)},
                              {"z_from_z", matrix.at(2, 2)},
                              {"move_z", matrix.at(2, 3)},
                              {"reach", reach_mm}};
  AddSizes(result, world);
  return result;
}

ToExtrude FindToExtrude(const MeshElements& elements, const ElementSet& set, const Matrix4& world) {
  ToExtrude result;
  ElementSet used = set;
  if (set.kind() == ElementKind::kVertex) {
    used = elements.Converted(set, ElementKind::kTriangle);
    if (used.empty()) {
      used = elements.Converted(set, ElementKind::kEdge);
      for (const std::uint32_t edge : used.Elements()) {
        used.Set(edge, elements.TriangleCountOf(edge) == 1);
      }
    }
    if (used.empty()) {
      used = set;
      result.makes_tips = !set.empty();
    }
  } else if (set.kind() == ElementKind::kShell) {
    used = elements.Converted(set, ElementKind::kTriangle);
  }
  result.selection = ForOperation(elements, used);
  if (used.kind() == ElementKind::kEdge) {
    for (const std::uint32_t edge : used.Elements()) {
      result.closed_edges += elements.TriangleCountOf(edge) > 1 ? 1U : 0U;
    }
  }
  const bool has_triangles = used.kind() == ElementKind::kTriangle;
  result.is_sheet = has_triangles && IsSheet(elements, used);

  Vec3d sum;
  double size = 0;
  const bool turns = IsMirrored(world);
  const auto add = [&](std::uint32_t triangle) {
    const Vec3d area = AreaOf(elements, triangle, world, turns);
    sum = sum + area;
    size += Length(area);
  };
  const ElementSet around = has_triangles ? used
                            : used.kind() == ElementKind::kEdge
                                ? elements.None(ElementKind::kTriangle)
                                : elements.TrianglesTouching(used);
  for (const std::uint32_t triangle : around.Elements()) {
    add(triangle);
  }
  if (used.kind() == ElementKind::kEdge) {
    // Only those beside an edge, and not those that touch an end of it.
    for (std::uint32_t i = 0; i < elements.triangles().size(); ++i) {
      if (std::ranges::any_of(elements.EdgesOf(i), [&used](std::uint32_t edge) {
            return edge != MeshElements::kNone && used.Contains(edge);
          })) {
        add(i);
      }
    }
  }
  constexpr double kNothing = 1e-6;
  if (Length(sum) > kNothing * size) {
    result.normal = Normalized(sum);
  }
  return result;
}

std::optional<OperationSettings> SettingsForExtruding(const Matrix4& world,
                                                      const ExtrudeRequest& request) {
  const auto to_mesh = world.Inverse();
  if (!to_mesh) {
    return std::nullopt;
  }
  const Vec3d move = to_mesh->TransformVector(request.move);
  OperationSettings result = {
      {"move_x", move.x},      {"move_y", move.y},
      {"move_z", move.z},      {"distance", request.own_way_mm},
      {"tip", request.tip_mm}, {"keeps_original", request.makes_solid ? 1 : 0}};
  AddSizes(result, world);
  return result;
}

Matrix4 LineUpChange(const MeshElements& elements, const ElementSet& set, const Matrix4& world,
                     const Matrix4& axes, LineUp line_up) {
  const ElementSet vertices = elements.Converted(set, ElementKind::kVertex);
  std::vector<Vec3d> places;
  places.reserve(vertices.count());
  Vec3d middle;
  for (const std::uint32_t vertex : vertices.Elements()) {
    places.push_back(world.TransformPoint(ToDouble(elements.Position(vertex))));
    middle = middle + places.back();
  }
  if (places.empty()) {
    return {};
  }
  middle = middle * (1.0 / static_cast<double>(places.size()));
  double reach = 0;
  for (Vec3d& place : places) {
    place = place - middle;
    reach = std::max(reach, Length(place));
  }
  Vec3d way;
  bool is_plane = false;
  switch (line_up) {
    case LineUp::kPlane:
      way = SquareToAll(places);
      is_plane = true;
      break;
    case LineUp::kLine: {
      const Vec3d thinnest = SquareToAll(places);
      // Counts more than all others together, so that the next one is square to it.
      constexpr double kMuch = 1000;
      places.push_back(thinnest * (kMuch * (reach + 1) * static_cast<double>(places.size())));
      way = Cross(thinnest, SquareToAll(places));
      break;
    }
    case LineUp::kSameX:
    case LineUp::kAlongX:
      way = axes.TransformVector({1, 0, 0});
      is_plane = line_up == LineUp::kSameX;
      break;
    case LineUp::kSameY:
    case LineUp::kAlongY:
      way = axes.TransformVector({0, 1, 0});
      is_plane = line_up == LineUp::kSameY;
      break;
    case LineUp::kSameZ:
    case LineUp::kAlongZ:
      way = axes.TransformVector({0, 0, 1});
      is_plane = line_up == LineUp::kSameZ;
      break;
  }
  const std::array<double, 3> w = {way.x, way.y, way.z};
  Matrix4 onto;
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 3; ++column) {
      const double along = w.at(row) * w.at(column);
      onto.at(row, column) = is_plane ? (row == column ? 1.0 : 0.0) - along : along;
    }
  }
  return Matrix4::Translation(middle) * onto * Matrix4::Translation(middle * -1);
}

MeshJob ToMerge(const MeshElements& elements, const ElementSet& set, const Matrix4& world,
                std::optional<double> within_mm) {
  MeshJob result{.operation = "merge_vertices",
                 .selection = ForOperation(elements, set),
                 .settings = {{"all", within_mm ? 0 : 1}, {"distance", within_mm.value_or(0)}}};
  AddSizes(result.settings, world);
  return result;
}

MeshJob ToAddFaces(const MeshElements& elements, const ElementSet& set) {
  constexpr std::size_t kMostCorners = 4;
  const bool is_edges = set.kind() == ElementKind::kVertex && set.count() > kMostCorners;
  return {.operation = "add_faces",
          .selection =
              ForOperation(elements, is_edges ? elements.Converted(set, ElementKind::kEdge) : set),
          .settings = {}};
}

MeshJob ToDivide(const MeshElements& elements, const ElementSet& set, int times) {
  ElementSet used = set;
  if (set.kind() == ElementKind::kVertex) {
    used = elements.Converted(set, ElementKind::kTriangle);
    if (used.empty()) {
      used = elements.Converted(set, ElementKind::kEdge);
    }
  }
  return {.operation = "subdivide",
          .selection = ForOperation(elements, used),
          .settings = {{"times", times}}};
}

double EdgeLengthFor(const MeshElements& elements, const ElementSet& set, double scale,
                     double wanted_mm) {
  const std::vector<std::uint32_t> triangles =
      elements.Converted(set, ElementKind::kTriangle).Elements();
  double area = 0;
  for (const std::uint32_t triangle : triangles) {
    const Triangle& t = elements.triangles()[triangle];
    const Vec3d corner = ToDouble(elements.Position(t[0]));
    area += Length(Cross(ToDouble(elements.Position(t[1])) - corner,
                         ToDouble(elements.Position(t[2])) - corner)) /
            2;
  }
  // Of a triangle with three sides of length 1.
  const double even_area = std::sqrt(3.0) / 4;
  const auto length_for = [&](double count) { return scale * std::sqrt(area / count / even_area); };
  constexpr double kMostTriangles = 5'000'000;
  return wanted_mm > 0 ? std::max(wanted_mm, length_for(kMostTriangles))
                       : length_for(std::max(1.0, static_cast<double>(triangles.size())));
}

MeshJob ToRemesh(const Part& part, const MeshElements& elements, const ElementSet& set,
                 double scale, double length_mm, bool keeps_sharp) {
  MeshJob result{.operation = "remesh", .selection = {}, .settings = {}};
  result.selection.triangles =
      WithoutColorBorders(part, elements.Converted(set, ElementKind::kTriangle).Elements());
  result.settings = {{"length", scale > 0 ? length_mm / scale : 0},
                     {"keeps_sharp", keeps_sharp ? 1 : 0}};
  return result;
}

MeshJob ToRebuild(const MeshElements& elements, const ElementSet& set, double scale,
                  double precision_mm, double gap_mm) {
  MeshJob result{.operation = "wrap", .selection = {}, .settings = {}, .takes_all = set.empty()};
  if (!set.empty()) {
    result.selection.triangles = elements.Converted(set, ElementKind::kTriangle).Elements();
  }
  if (scale > 0) {
    result.settings = {{"precision", precision_mm / scale}, {"gap", gap_mm / scale}};
  }
  return result;
}

MeshJob ToSimplify(const Part& part, const MeshElements& elements, const ElementSet& set,
                   double scale, const AreaSimplifyRequest& request) {
  MeshJob result{.operation = "simplify", .selection = {}, .settings = {}};
  result.selection.triangles = elements.Converted(set, ElementKind::kTriangle).Elements();
  const auto selected = static_cast<double>(result.selection.triangles.size());
  const auto all = static_cast<double>(part.mesh->triangles().size());
  result.selection.triangles = WithoutColorBorders(part, std::move(result.selection.triangles));
  result.settings = {{"triangles", std::ceil(all - selected +
                                             selected * std::clamp(request.kept_share, 0.0, 1.0))},
                     {"change_mm", scale > 0 ? request.most_mm / scale : 0}};
  return result;
}

MeshJob ToSmooth(const MeshElements& elements, const ElementSet& set, double strength) {
  return {.operation = "smooth",
          .selection = ForOperation(elements, set),
          .settings = {{"strength", strength}}};
}

namespace {

// The edges of the selection that have a triangle on one side only.
MeshSelection OpenEdgesOf(const MeshElements& elements, const ElementSet& set) {
  if (set.empty()) {
    return {};
  }
  ElementSet edges = elements.Converted(set, ElementKind::kEdge);
  for (std::uint32_t i = 0; i < edges.size(); ++i) {
    if (elements.TriangleCountOf(i) != 1) {
      edges.Set(i, false);
    }
  }
  return ForOperation(elements, edges);
}

}  // namespace

MeshJob ToStitch(const MeshElements& elements, const ElementSet& set, double scale,
                 double within_mm) {
  return {.operation = "stitch",
          .selection = OpenEdgesOf(elements, set),
          .settings = {{"distance", within_mm / scale}},
          .takes_all = set.empty()};
}

MeshJob ToFillHoles(const MeshElements& elements, const ElementSet& set, double scale,
                    double longest_mm, HoleFilling filling) {
  return {.operation = "fill_holes",
          .selection = OpenEdgesOf(elements, set),
          .settings = {{"largest", longest_mm / scale},
                       {"uses_middle", filling == HoleFilling::kMiddle ? 1 : 0},
                       {"is_curved", filling == HoleFilling::kCurved ? 1 : 0}},
          .takes_all = set.empty()};
}

MeshJob ToTurnFaces(const MeshElements& elements, const ElementSet& set) {
  return {.operation = "fix_facing",
          .selection = ForOperation(elements, elements.Converted(set, ElementKind::kTriangle)),
          .settings = {},
          .takes_all = set.empty()};
}

std::optional<OperationSettings> ThickenSettings(const Matrix4& world,
                                                 const ThickenRequest& request) {
  const auto to_mesh = world.Inverse();
  if (!to_mesh) {
    return std::nullopt;
  }
  OperationSettings result = {{"thickness", request.thickness_mm},
                              {"other_side", request.other_side ? 1 : 0},
                              {"may_cut", request.may_cut ? 1 : 0}};
  AddSizes(result, world);
  if (request.way) {
    // In millimeters along the axes of the mesh.
    const Vec3d size = SizeOfUnits(world);
    const Vec3d way = to_mesh->TransformVector(*request.way) * (request.other_side ? -1 : 1);
    result["way_x"] = way.x * size.x;
    result["way_y"] = way.y * size.y;
    result["way_z"] = way.z * size.z;
  }
  return result;
}

std::optional<MeshJob> ToThicken(const MeshElements& elements, const ElementSet& set,
                                 const Matrix4& world, const ThickenRequest& request) {
  std::optional<OperationSettings> settings = ThickenSettings(world, request);
  if (!settings) {
    return std::nullopt;
  }
  return MeshJob{.operation = "thicken",
                 .selection = ForOperation(elements, elements.TrianglesTouching(set)),
                 .settings = *std::move(settings),
                 .takes_all = set.empty()};
}

std::optional<HollowSide> FindHollowSide(const Mesh& mesh, std::span<const std::uint32_t> triangles,
                                         const Matrix4& world, MemoryBudget& memory) {
  const MeshPtr joined = WithJoinedVertices(mesh, memory);
  const Mesh& used = joined ? *joined : mesh;
  const BudgetVector<Side> across =
      SideTable(used.triangles(), used.vertices().size(), memory).Across(memory);
  const OpenShells open =
      FindOpenShells(used, across, triangles, SizeOfUnits(world), memory, [] {});
  const auto to_mesh = world.Inverse();
  if (open.triangles.empty() || !to_mesh) {
    return std::nullopt;
  }
  HollowSide result = HollowSideOf(used, open);
  result.place = world.TransformPoint(result.place);
  // It is square to the surface, and has to stay so if the part is stretched.
  const Vec3d& d = result.direction;
  const auto along = [&](std::size_t axis) {
    return to_mesh->at(0, axis) * d.x + to_mesh->at(1, axis) * d.y + to_mesh->at(2, axis) * d.z;
  };
  result.direction = Normalized({along(0), along(1), along(2)});
  return result;
}

}  // namespace mulciber
