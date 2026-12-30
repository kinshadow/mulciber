#include "core/document/mesh_change.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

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

}  // namespace mulciber
