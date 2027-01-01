#include "core/document/mesh_edit.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <limits>
#include <new>
#include <span>
#include <utility>

#include "core/document/object_operation.h"
#include "core/geometry/joined_vertices.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

const Object* FindObject(const Scene& scene, const InstanceId& copy) {
  const auto object = std::ranges::find(scene.objects, copy.object, &Object::id);
  return object != scene.objects.end() && copy.index < object->instances.size() ? &*object
                                                                                : nullptr;
}

}  // namespace

const Part* FindPart(const Scene& scene, const EditedPart& place) {
  const Object* const object = FindObject(scene, place.copy);
  return object != nullptr && place.part < object->parts.size() ? &object->parts[place.part]
                                                                : nullptr;
}

Matrix4 WorldOf(const Scene& scene, const EditedPart& place) {
  const Object* const object = FindObject(scene, place.copy);
  return scene.WorldTransform(object->instances[place.copy.index]) *
         object->parts[place.part].transform;
}

std::optional<Scene> WithNothingElse(const Scene& scene, const EditedPart& place) {
  const Part* const part = FindPart(scene, place);
  if (part == nullptr) {
    return std::nullopt;
  }
  const Object& object = *FindObject(scene, place.copy);
  Scene result = scene;
  result.objects = {Object{object.id, object.name, {*part}, {object.instances[place.copy.index]}}};
  return result;
}

std::optional<Scene> WithCopyAlone(const Scene& scene, const InstanceId& copy, ObjectId new_id) {
  const Object* const object = FindObject(scene, copy);
  if (object == nullptr || object->instances.size() < 2) {
    return std::nullopt;
  }
  Scene result = scene;
  const auto old = std::ranges::find(result.objects, copy.object, &Object::id);
  Object alone = *old;
  alone.id = new_id;
  alone.instances = {old->instances[copy.index]};
  old->instances.erase(old->instances.begin() + static_cast<std::ptrdiff_t>(copy.index));
  result.objects.insert(old + 1, std::move(alone));
  return result;
}

std::variant<ChangedObjects, ObjectChangeError> WithOperation(
    const Scene& scene, const EditedPart& place, std::string_view operation,
    const MeshSelection& selection, const OperationSettings& settings, SolidProgress& progress,
    MemoryBudget& memory, std::vector<std::uint32_t>* where) {
  const MeshOperation* const found = FindOperation(operation);
  if (found == nullptr) {
    return ObjectChangeError::kNotInThisBuild;
  }
  const Part* const before = FindPart(scene, place);
  if (before == nullptr) {
    return ObjectChangeError::kFailed;
  }
  try {
    progress.StartStep(0, 1);
    ObjectOperationContext context(memory, progress);
    const MeshPtr joined =
        found->info().needs_joined ? WithJoinedVertices(*before->mesh, memory) : nullptr;
    const auto run = found->Run(joined ? *joined : *before->mesh, selection, settings, context);
    if (const auto* error = std::get_if<OperationError>(&run)) {
      if (where != nullptr) {
        *where = error->where;
      }
      return error->kind == OperationError::Kind::kNothingLeft ? ObjectChangeError::kNothingLeft
                                                               : ErrorFor(*error);
    }
    const auto& done = std::get<OperationResult>(run);
    ChangedObjects result{.scene = scene};
    if (!done.mesh) {
      return result;
    }
    const auto object = std::ranges::find(result.scene.objects, place.copy.object, &Object::id);
    Part& part = object->parts[place.part];
    part.mesh = done.mesh;
    part.ForgetSettings();
    CarryOver(part, *before, done.sources);
    result.is_changed = true;
    result.selected = done.selected;
    if (result.selected.empty() && !selection.triangles.empty()) {
      // What became of the triangles is known without asking the operation.
      std::vector<std::uint8_t> was_selected(before->mesh->triangles().size(), 0);
      for (const std::uint32_t triangle : selection.triangles) {
        was_selected.at(triangle) = 1;
      }
      for (std::uint32_t i = 0; i < done.sources.size(); ++i) {
        const std::uint32_t source = done.sources[i].triangle;
        if (source != TriangleSource::kNew && was_selected[source] != 0) {
          result.selected.triangles.push_back(i);
        }
      }
    }
    if (result.selected.empty() && found->info().needs_joined) {
      // What was repaired.
      for (std::uint32_t i = 0; i < done.sources.size(); ++i) {
        if (done.sources[i].triangle == TriangleSource::kNew || done.sources[i].is_changed) {
          result.selected.triangles.push_back(i);
        }
      }
    }
    result.fixed = done.fixed;
    result.short_of = done.short_of;
    result.cut_away = done.cut_away;
    result.sources = done.sources;
    result.change_mm = done.largest_move_mm * LargestScale(*object, part);
    return result;
  } catch (const std::bad_alloc&) {
    return ObjectChangeError::kOutOfMemory;
  } catch (const std::exception&) {
    return ObjectChangeError::kFailed;
  }
}

std::uint32_t ElementAt(const MeshElements& elements, ElementKind kind, std::uint32_t triangle,
                        const Vec3d& point, const Matrix4& world) {
  if (kind == ElementKind::kTriangle) {
    return triangle;
  }
  if (kind == ElementKind::kShell) {
    return elements.ShellOf(triangle);
  }
  std::uint32_t nearest = MeshElements::kNone;
  double distance = std::numeric_limits<double>::infinity();
  const auto place = [&](std::size_t corner) {
    return world.TransformPoint(
        ToDouble(elements.Position(elements.triangles()[triangle].at(corner % 3))));
  };
  for (std::size_t i = 0; i < 3; ++i) {
    const Vec3d from = place(i);
    std::uint32_t element = elements.triangles()[triangle].at(i);
    Vec3d away = point - from;
    if (kind == ElementKind::kEdge) {
      element = elements.EdgesOf(triangle).at(i);
      const Vec3d along = place(i + 1) - from;
      const double length_squared = Dot(along, along);
      if (element == MeshElements::kNone || !(length_squared > 0)) {
        continue;
      }
      away = away - along * std::clamp(Dot(away, along) / length_squared, 0.0, 1.0);
    }
    if (Length(away) < distance) {
      nearest = element;
      distance = Length(away);
    }
  }
  return nearest;
}

std::vector<std::array<Vec3d, 2>> BoxAround(std::span<const Facet> facets) {
  std::vector<std::array<Vec3d, 2>> lines;
  if (facets.empty()) {
    return lines;
  }
  Bounds box{facets.front()[0], facets.front()[0]};
  for (const Facet& facet : facets) {
    for (const Vec3d& corner : facet) {
      box = box.MergedWith({corner, corner});
    }
  }
  const auto corner = [&box](unsigned number) {
    return Vec3d{(number & 1U) != 0 ? box.maximum.x : box.minimum.x,
                 (number & 2U) != 0 ? box.maximum.y : box.minimum.y,
                 (number & 4U) != 0 ? box.maximum.z : box.minimum.z};
  };
  for (unsigned from = 0; from < 8; ++from) {
    for (const unsigned axis : {1U, 2U, 4U}) {
      if ((from & axis) == 0) {
        lines.push_back({corner(from), corner(from | axis)});
      }
    }
  }
  return lines;
}

ElementLook LookOf(const MeshElements& elements, const ElementSet& set, const Matrix4& world) {
  ElementLook result;
  if (set.empty()) {
    return result;
  }
  if ((set.kind() == ElementKind::kVertex && set.count() > ElementLook::kMostPoints) ||
      (set.kind() == ElementKind::kEdge && set.count() > ElementLook::kMostLines)) {
    return LookOf(elements, elements.Converted(set, ElementKind::kTriangle), world);
  }
  const auto place = [&](std::uint32_t vertex) {
    return world.TransformPoint(ToDouble(elements.Position(vertex)));
  };
  const auto add_line = [&](std::uint32_t edge) {
    const auto [from, to] = elements.edges()[edge];
    result.lines.push_back({place(from), place(to)});
  };
  if (set.kind() == ElementKind::kVertex) {
    result.points.reserve(set.count());
    for (std::uint32_t i = 0; i < set.size(); ++i) {
      if (set.Contains(i)) {
        result.points.push_back(place(i));
      }
    }
    return result;
  }
  if (set.kind() == ElementKind::kEdge) {
    result.lines.reserve(set.count());
    for (std::uint32_t i = 0; i < set.size(); ++i) {
      if (set.Contains(i)) {
        add_line(i);
      }
    }
    return result;
  }
  const ElementSet triangles = elements.TrianglesTouching(set);
  std::vector<std::uint8_t> counts(elements.edges().size(), 0);  // Up to 2.
  result.facets.reserve(triangles.count());
  for (std::uint32_t i = 0; i < triangles.size(); ++i) {
    if (!triangles.Contains(i)) {
      continue;
    }
    const auto [a, b, c] = elements.triangles()[i];
    result.facets.push_back({place(a), place(b), place(c)});
    for (const std::uint32_t edge : elements.EdgesOf(i)) {
      if (edge != MeshElements::kNone && counts[edge] < 2) {
        ++counts[edge];
      }
    }
  }
  for (std::uint32_t i = 0; i < counts.size(); ++i) {
    if (counts[i] == 1) {
      add_line(i);
    }
  }
  if (result.lines.empty()) {
    // What is closed has no border.
    for (std::uint32_t i = 0; i < counts.size(); ++i) {
      if (counts[i] > 0 && elements.IsSharp(i)) {
        add_line(i);
      }
    }
    if (result.lines.empty()) {
      result.lines = BoxAround(result.facets);
    }
  }
  return result;
}

}  // namespace mulciber
