#include "core/document/combine.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "core/document/arrange.h"

namespace mulciber {
namespace {

using Kind = CombineError::Kind;

struct Found {
  const Object* object = nullptr;
  Matrix4 world;
};

std::optional<Found> Find(const Scene& scene, const InstanceId& id) {
  const auto object = std::ranges::find(scene.objects, id.object, &Object::id);
  if (object == scene.objects.end() || id.index >= object->instances.size()) {
    return std::nullopt;
  }
  return Found{&*object, scene.WorldTransform(object->instances[id.index])};
}

CombineError ToCombineError(const SolidError& error, ObjectId object) {
  switch (error.kind) {
    case SolidError::Kind::kNotSolid:
      return {.kind = Kind::kNotSolid, .object = object};
    case SolidError::Kind::kTooLarge:
      return {.kind = Kind::kTooLarge};
    case SolidError::Kind::kCanceled:
      return {.kind = Kind::kCanceled};
    case SolidError::Kind::kFailed:
      break;
  }
  return {.kind = Kind::kFailed};
}

// `to_local` goes from the world to where the result is.
SolidGroup GroupOf(const Found& found, const Matrix4& to_local) {
  SolidGroup result;
  for (const Part& part : found.object->parts) {
    const PlacedMesh placed{part.mesh, to_local * found.world * part.transform};
    if (part.role == PartRole::kNormal) {
      result.added.push_back(placed);
    } else if (part.role == PartRole::kNegative) {
      result.removed.push_back(placed);
    }
  }
  return result;
}

bool MayTouch(const Bounds& a, const Bounds& b) {
  return a.minimum.x <= b.maximum.x && b.minimum.x <= a.maximum.x && a.minimum.y <= b.maximum.y &&
         b.minimum.y <= a.maximum.y && a.minimum.z <= b.maximum.z && b.minimum.z <= a.maximum.z;
}

// Of the normal parts.
bool MayTouch(const Bounds& bounds, const Found& other) {
  return std::ranges::any_of(other.object->parts, [&](const Part& part) {
    return part.role == PartRole::kNormal &&
           MayTouch(bounds, part.mesh->BoundsAfter(other.world * part.transform));
  });
}

Part WithMesh(Part part, MeshPtr mesh) {
  part.mesh = std::move(mesh);
  part.surface = nullptr;
  part.primitive.reset();
  return part;
}

// Puts `added` in the place of the copy `old`, and takes away `removed`.
CombineResult Replaced(Scene scene, const InstanceId& old, std::vector<Object> added,
                       Selection removed) {
  Selection changed;
  for (const Object& object : added) {
    changed.insert({object.id, 0});
  }
  const auto place = std::ranges::find(scene.objects, old.object, &Object::id);
  scene.objects.insert(place + 1, std::make_move_iterator(added.begin()),
                       std::make_move_iterator(added.end()));
  removed.insert(old);
  return {Without(scene, removed), std::move(changed)};
}

// Adds the others to the base as negative parts.
std::variant<CombineResult, CombineError> WithHolesOf(const Scene& scene,
                                                      const CombineRequest& request,
                                                      const Found& base,
                                                      const std::vector<Found>& others) {
  const std::optional<Matrix4> to_base = base.world.Inverse();
  if (!to_base) {
    return CombineError{};
  }
  Object result = *base.object;
  result.id = request.new_id;
  result.instances = {base.object->instances[request.base.index]};
  for (const Found& other : others) {
    for (Part part : other.object->parts) {
      if (part.role == PartRole::kNegative) {
        return CombineError{.kind = Kind::kCutterHasHoles, .object = other.object->id};
      }
      if (part.role == PartRole::kNormal) {
        part.role = PartRole::kNegative;
        part.transform = *to_base * other.world * part.transform;
        part.surface = nullptr;
        result.parts.push_back(std::move(part));
      }
    }
  }
  Selection removed;
  if (!request.keeps_others) {
    removed.insert(request.others.begin(), request.others.end());
  }
  std::vector<Object> added;
  added.push_back(std::move(result));
  return Replaced(scene, request.base, std::move(added), std::move(removed));
}

}  // namespace

std::variant<CombineResult, CombineError> CombineObjects(const Scene& scene,
                                                         const CombineRequest& request,
                                                         SolidProgress& progress) {
  const std::optional<Found> base = Find(scene, request.base);
  std::vector<Found> others;
  for (const InstanceId& id : request.others) {
    if (const auto other = Find(scene, id)) {
      others.push_back(*other);
    }
  }
  if (!base || others.empty()) {
    return CombineError{};
  }
  if (request.makes_holes && request.operation == BooleanOperation::kSubtract) {
    return WithHolesOf(scene, request, *base, others);
  }
  // The base is the first group.
  const auto error_for = [&](const SolidError& error) {
    return ToCombineError(error,
                          (error.group == 0 ? *base : others.at(error.group - 1)).object->id);
  };

  Object result;
  result.id = request.new_id;
  result.name = base->object->name;
  result.file_data = base->object->file_data;
  result.instances = {base->object->instances[request.base.index]};
  bool has_changed = false;
  const bool is_merge = request.operation == BooleanOperation::kMerge;
  const auto normal_parts = static_cast<std::size_t>(
      std::ranges::count(base->object->parts, PartRole::kNormal, &Part::role));
  std::size_t step = 0;
  for (const Part& part : base->object->parts) {
    if (part.role != PartRole::kNormal) {
      if (!is_merge || part.role != PartRole::kNegative) {
        result.parts.push_back(part);
      }
      continue;
    }
    if (is_merge && has_changed) {
      continue;  // Is already in the first part.
    }
    progress.StartStep(step++, is_merge ? 1 : normal_parts);
    const Matrix4 world = base->world * part.transform;
    const std::optional<Matrix4> inverse = world.Inverse();
    if (!inverse) {
      return CombineError{};
    }
    const Matrix4 to_local = *inverse;
    std::vector<SolidGroup> groups;
    if (is_merge) {
      groups.push_back(GroupOf(*base, to_local));
    } else {
      groups.push_back({{{part.mesh, Matrix4()}}, {}});
      const Bounds bounds = part.mesh->BoundsAfter(world);
      if (request.operation == BooleanOperation::kSubtract &&
          std::ranges::none_of(others,
                               [&](const Found& other) { return MayTouch(bounds, other); })) {
        result.parts.push_back(part);
        continue;
      }
    }
    for (const Found& other : others) {
      groups.push_back(GroupOf(other, to_local));
    }
    auto combined = CombineGroups(groups, request.operation, progress);
    if (const auto* error = std::get_if<SolidError>(&combined)) {
      return error_for(*error);
    }
    has_changed = true;
    if (MeshPtr mesh = std::get<MeshPtr>(std::move(combined))) {
      result.parts.push_back(WithMesh(part, std::move(mesh)));
    }
  }
  if (!has_changed) {
    return CombineError{.kind = Kind::kNoContact};
  }
  if (std::ranges::none_of(result.parts,
                           [](const Part& part) { return part.role == PartRole::kNormal; })) {
    return CombineError{.kind = Kind::kNothingLeft};
  }
  if (is_merge) {
    const Matrix4 to_base = base->world.Inverse().value_or(Matrix4());
    for (const Found& other : others) {
      for (Part part : other.object->parts) {
        if (part.role != PartRole::kNormal && part.role != PartRole::kNegative) {
          part.transform = to_base * other.world * part.transform;
          result.parts.push_back(std::move(part));
        }
      }
    }
  }
  Selection removed;
  if (is_merge || !request.keeps_others) {
    removed.insert(request.others.begin(), request.others.end());
  }
  std::vector<Object> added;
  added.push_back(std::move(result));
  return Replaced(scene, request.base, std::move(added), std::move(removed));
}

std::variant<CombineResult, CombineError> CutHoles(const Scene& scene,
                                                   const CutHolesRequest& request,
                                                   SolidProgress& progress) {
  CombineResult result{scene, {}};
  const auto is_hole = [&](const Object& object, std::size_t part) {
    return object.parts[part].role == PartRole::kNegative && request.part.value_or(part) == part;
  };
  std::size_t step_count = 0;
  for (const Object& object : scene.objects) {
    if (std::ranges::find(request.objects, object.id) != request.objects.end()) {
      step_count += object.parts.size();
    }
  }
  std::size_t step = 0;
  bool has_cut = false;
  for (Object& object : result.scene.objects) {
    if (std::ranges::find(request.objects, object.id) == request.objects.end()) {
      continue;
    }
    std::vector<Part> parts;
    bool is_cut = false;
    for (std::size_t i = 0; i < object.parts.size(); ++i) {
      progress.StartStep(step++, step_count);
      const Part& part = object.parts[i];
      if (is_hole(object, i)) {
        continue;
      }
      SolidGroup holes;
      const std::optional<Matrix4> to_local = part.transform.Inverse();
      if (part.role == PartRole::kNormal && to_local) {
        const Bounds bounds = part.mesh->BoundsAfter(part.transform);
        for (std::size_t j = 0; j < object.parts.size(); ++j) {
          const Part& hole = object.parts[j];
          if (is_hole(object, j) && MayTouch(bounds, hole.mesh->BoundsAfter(hole.transform))) {
            holes.added.push_back({hole.mesh, *to_local * hole.transform});
          }
        }
      }
      if (holes.added.empty()) {
        parts.push_back(part);
        continue;
      }
      const std::vector<SolidGroup> groups = {{{{part.mesh, Matrix4()}}, {}}, std::move(holes)};
      auto combined = CombineGroups(groups, BooleanOperation::kSubtract, progress);
      if (const auto* error = std::get_if<SolidError>(&combined)) {
        return ToCombineError(*error, object.id);
      }
      is_cut = true;
      if (MeshPtr mesh = std::get<MeshPtr>(std::move(combined))) {
        parts.push_back(WithMesh(part, std::move(mesh)));
      }
    }
    if (!is_cut) {
      continue;
    }
    if (std::ranges::none_of(parts,
                             [](const Part& part) { return part.role == PartRole::kNormal; })) {
      return CombineError{.kind = Kind::kNothingLeft, .object = object.id};
    }
    has_cut = true;
    object.parts = std::move(parts);
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      result.changed.insert({object.id, i});
    }
  }
  if (!has_cut) {
    return CombineError{.kind = Kind::kNoContact};
  }
  return result;
}

std::variant<CombineResult, CombineError> SplitObjects(const Scene& scene,
                                                       const SplitRequest& request,
                                                       SolidProgress& progress) {
  std::size_t step_count = 0;
  for (const InstanceId& id : request.objects) {
    const auto found = Find(scene, id);
    step_count += found ? found->object->parts.size() : 0;
  }
  std::size_t step = 0;
  std::size_t next_id = 0;
  bool has_cut = false;
  CombineResult result{scene, {}};
  // From the last to the first, since taking a copy away changes the numbers of those after it.
  for (auto id = request.objects.rbegin(); id != request.objects.rend(); ++id) {
    const auto found = Find(scene, *id);
    if (!found || next_id + 1 >= request.new_ids.size()) {
      continue;
    }
    Object above;
    above.id = request.new_ids[next_id++];
    above.name = found->object->name;
    above.file_data = found->object->file_data;
    above.instances = {found->object->instances[id->index]};
    Object below = above;
    below.id = request.new_ids[next_id++];
    for (const Part& part : found->object->parts) {
      progress.StartStep(step++, step_count);
      const Matrix4 world = found->world * part.transform;
      const std::optional<Matrix4> to_local = world.Inverse();
      if (!to_local) {
        return CombineError{};
      }
      // The plane inside the part. A normal follows the inverse of a transform the other way
      // around, so that it stays square to the plane also after uneven scaling.
      const Vec3d normal{Dot(world.TransformVector({1, 0, 0}), request.normal),
                         Dot(world.TransformVector({0, 1, 0}), request.normal),
                         Dot(world.TransformVector({0, 0, 1}), request.normal)};
      const Vec3d point = to_local->TransformPoint(request.point);
      // Parts on one side don't have to be solid, and stay as they are.
      bool has_above = false;
      bool has_below = false;
      const double height = Dot(normal, point);
      const double tolerance = Length(normal) * 1e-6 * (1 + Length(part.mesh->bounds().size()));
      for (const Vec3f& vertex : part.mesh->vertices()) {
        const double distance = Dot(normal, ToDouble(vertex)) - height;
        has_above = has_above || distance > tolerance;
        has_below = has_below || distance < -tolerance;
      }
      if (!has_above || !has_below) {
        (has_above ? above : below).parts.push_back(part);
        continue;
      }
      auto split = SplitByPlane(part.mesh, point, normal, progress);
      if (const auto* error = std::get_if<SolidError>(&split)) {
        return ToCombineError(*error, found->object->id);
      }
      auto& halves = std::get<SplitMesh>(split);
      if (halves.above) {
        above.parts.push_back(WithMesh(part, std::move(halves.above)));
      }
      if (halves.below) {
        below.parts.push_back(WithMesh(part, std::move(halves.below)));
      }
    }
    if (above.parts.empty() || below.parts.empty()) {
      result.changed.insert(*id);
      continue;
    }
    has_cut = true;
    std::vector<Object> added;
    if (request.kept != KeptSide::kBelow) {
      added.push_back(std::move(above));
    }
    if (request.kept != KeptSide::kAbove) {
      added.push_back(std::move(below));
    }
    CombineResult replaced = Replaced(std::move(result.scene), *id, std::move(added), {});
    result.scene = std::move(replaced.scene);
    // The copies after it have moved up.
    Selection moved;
    for (const InstanceId& other : result.changed) {
      const bool is_after = other.object == id->object && other.index > id->index;
      moved.insert({other.object, is_after ? other.index - 1 : other.index});
    }
    result.changed = std::move(moved);
    result.changed.merge(replaced.changed);
  }
  if (!has_cut) {
    return CombineError{.kind = Kind::kNoContact};
  }
  return result;
}

}  // namespace mulciber
