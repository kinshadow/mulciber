#include "core/document/combine.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "core/document/arrange.h"
#include "core/document/carried_surface.h"
#include "core/geometry/face_gaps.h"
#include "core/geometry/join_openings.h"
#include "core/geometry/plane_section.h"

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

// How the triangles of a mesh are used.
enum class Use {
  kSurface,  // They stay on the outside, with what is on them.
  kCut,      // They become a new surface.
};

// Meshes to combine, and what their triangles bring along to the result.
class Ingredients {
 public:
  Ingredients(const Scene& scene, const PaintingChoice& choice) : choice_(choice) {
    if (choice.new_surfaces == PaintingChoice::NewSurfaces::kFilament &&
        choice.filament < scene.filaments.size()) {
      new_filament_ = choice.filament;
    }
  }

  // All parts of a group must be added before the next group. `transform` goes from the part to the
  // result.
  void Add(const Part& part, const Matrix4& transform, Use use, bool is_removed = false) {
    const bool brings_own =
        choice_.is_kept &&
        (use == Use::kSurface || choice_.new_surfaces == PaintingChoice::NewSurfaces::kCutter);
    Source source{{}, is_removed};
    if (brings_own) {
      source.surface = {.part = &part,
                        .transform = transform,
                        .filament = {},
                        .has_attributes = use == Use::kSurface};
    } else {
      source.surface = NewSurface();
    }
    // Only then does it matter which triangle it was.
    const bool is_traced =
        brings_own && (part.surface != nullptr || (part.file_data && part.file_data->attributes));
    const PlacedMesh placed{part.mesh, transform, is_traced};
    (is_removed ? groups_.back().removed : groups_.back().added).push_back(placed);
    sources_.back().push_back(source);
  }

  // `to_local` goes from the world to where the result is.
  void AddGroup(const Found& found, const Matrix4& to_local, Use use) {
    StartGroup();
    for (const Part& part : found.object->parts) {
      const Matrix4 transform = to_local * found.world * part.transform;
      if (part.role == PartRole::kNormal) {
        Add(part, transform, use);
      } else if (part.role == PartRole::kNegative) {
        // Inside its object, it is always what cuts.
        Add(part, transform, Use::kCut, true);
      }
    }
  }

  // Something that belongs to no part.
  void AddFilling(MeshPtr mesh, const Matrix4& transform) {
    groups_.back().added.push_back({std::move(mesh), transform, false});
    sources_.back().push_back({{}, false});
  }

  void StartGroup() {
    groups_.emplace_back();
    sources_.emplace_back();
  }

  const std::vector<SolidGroup>& groups() const { return groups_; }

  // In the order of SolidTriangle::mesh.
  std::vector<SurfaceSource> Sources() const {
    std::vector<SurfaceSource> result;
    for (const std::vector<Source>& group : sources_) {
      for (const bool is_removed : {false, true}) {
        for (const Source& source : group) {
          if (source.is_removed == is_removed) {
            result.push_back(source.surface);
          }
        }
      }
    }
    return result;
  }

  // Of a surface that no part brings.
  SurfaceSource NewSurface() const {
    return {.part = nullptr,
            .transform = {},
            .filament = choice_.is_kept ? new_filament_ : std::nullopt,
            .has_attributes = false};
  }

 private:
  struct Source {
    SurfaceSource surface;
    bool is_removed = false;
  };

  PaintingChoice choice_;
  std::optional<std::size_t> new_filament_;
  std::vector<SolidGroup> groups_;
  std::vector<std::vector<Source>> sources_;
};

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

// `to_world` goes from the part. If painting isn't kept, `sources` is empty.
Part WithMesh(Part part, SolidMesh mesh, const std::vector<SurfaceSource>& sources,
              const Matrix4& to_world, const SolidProgress& progress) {
  part.mesh = std::move(mesh.mesh);
  part.surface = nullptr;
  part.primitive.reset();
  if (!sources.empty()) {
    CarrySurface(part, mesh.origins, sources, FinestPaint(to_world),
                 [&] { return progress.is_canceled(); });
  }
  return part;
}

// Empty if painting isn't kept.
template <typename Request>
std::vector<SurfaceSource> SourcesFor(const Ingredients& ingredients, const Request& request) {
  return request.painting.is_kept ? ingredients.Sources() : std::vector<SurfaceSource>();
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
    Ingredients ingredients(scene, request.painting);
    if (is_merge) {
      ingredients.AddGroup(*base, to_local, Use::kSurface);
    } else {
      ingredients.StartGroup();
      ingredients.Add(part, Matrix4(), Use::kSurface);
      const Bounds bounds = part.mesh->BoundsAfter(world);
      if (request.operation == BooleanOperation::kSubtract &&
          std::ranges::none_of(others,
                               [&](const Found& other) { return MayTouch(bounds, other); })) {
        result.parts.push_back(part);
        continue;
      }
    }
    for (const Found& other : others) {
      ingredients.AddGroup(other, to_local, is_merge ? Use::kSurface : Use::kCut);
    }
    auto combined = CombineGroups(ingredients.groups(), request.operation, progress);
    if (const auto* error = std::get_if<SolidError>(&combined)) {
      return error_for(*error);
    }
    has_changed = true;
    if (auto& mesh = std::get<SolidMesh>(combined); mesh.mesh) {
      result.parts.push_back(
          WithMesh(part, std::move(mesh), SourcesFor(ingredients, request), world, progress));
    }
  }
  if (progress.is_canceled()) {
    return CombineError{.kind = Kind::kCanceled};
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

namespace {

// After `transform`, with its triangles in the same order. They still look outward if that mirrors.
MeshPtr Moved(const Mesh& mesh, const Matrix4& transform) {
  std::vector<Vec3f> vertices;
  vertices.reserve(mesh.vertices().size());
  for (const Vec3f& vertex : mesh.vertices()) {
    vertices.push_back(ToFloat(transform.TransformPoint(ToDouble(vertex))));
  }
  std::vector<Triangle> triangles(mesh.triangles().begin(), mesh.triangles().end());
  const bool mirrors =
      Dot(Cross(transform.TransformVector({1, 0, 0}), transform.TransformVector({0, 1, 0})),
          transform.TransformVector({0, 0, 1})) < 0;
  if (mirrors) {
    for (Triangle& triangle : triangles) {
      std::swap(triangle[1], triangle[2]);
    }
  }
  const Mesh::CreateResult result = Mesh::Create(std::move(vertices), std::move(triangles));
  const MeshPtr* created = std::get_if<MeshPtr>(&result);
  return created != nullptr ? *created : nullptr;
}

// The normal parts of the objects to join, in the world.
struct JoinedParts {
  std::vector<MeshPtr> meshes;
  std::vector<const Part*> parts;
  std::vector<Matrix4> transforms;   // From the part to the world.
  std::vector<std::size_t> objects;  // Which object it is of.
};

// Nothing if one of them can't be used.
std::optional<JoinedParts> PartsToJoin(const std::vector<Found>& objects) {
  JoinedParts result;
  for (std::size_t i = 0; i < objects.size(); ++i) {
    for (const Part& part : objects[i].object->parts) {
      if (part.role == PartRole::kNormal) {
        const Matrix4 world = objects[i].world * part.transform;
        result.meshes.push_back(Moved(*part.mesh, world));
        result.parts.push_back(&part);
        result.transforms.push_back(world);
        result.objects.push_back(i);
        if (!result.meshes.back()) {
          return std::nullopt;
        }
      }
    }
  }
  return result;
}

// The first object that isn't in any of the pairs.
std::optional<CombineError> WithoutPartner(const std::vector<Found>& objects,
                                           const std::vector<bool>& has_partner) {
  const auto alone = std::ranges::find(has_partner, false);
  if (alone == has_partner.end()) {
    return std::nullopt;
  }
  const auto index = static_cast<std::size_t>(alone - has_partner.begin());
  return CombineError{.kind = Kind::kNoPartner, .object = objects[index].object->id};
}

// Merges solids and what is between them. The mesh is where `to_local` puts it.
std::variant<Part, CombineError> JoinSolids(const Scene& scene, const JoinRequest& request,
                                            const std::vector<Found>& objects,
                                            const JoinedParts& parts, const Part& first,
                                            const Matrix4& to_local, SolidProgress& progress,
                                            JoinReport& report) {
  std::vector<bool> has_partner(objects.size(), false);
  std::vector<MeshPtr> fillings;
  for (std::size_t i = 0; i < parts.meshes.size(); ++i) {
    for (std::size_t j = i + 1; j < parts.meshes.size(); ++j) {
      if (parts.objects[i] == parts.objects[j]) {
        continue;
      }
      auto found = FillFaceGaps(*parts.meshes[i], *parts.meshes[j], request.largest_gap, progress);
      if (const auto* error = std::get_if<SolidError>(&found)) {
        return ToCombineError(*error, objects[parts.objects[i]].object->id);
      }
      for (MeshPtr& filling : std::get<std::vector<MeshPtr>>(found)) {
        has_partner[parts.objects[i]] = true;
        has_partner[parts.objects[j]] = true;
        fillings.push_back(std::move(filling));
      }
    }
  }
  if (const auto error = WithoutPartner(objects, has_partner)) {
    return *error;
  }
  report.joined_faces = fillings.size();

  Ingredients ingredients(scene, request.painting);
  for (const Found& object : objects) {
    ingredients.AddGroup(object, to_local, Use::kSurface);
  }
  ingredients.StartGroup();
  for (MeshPtr& filling : fillings) {
    ingredients.AddFilling(std::move(filling), to_local);
  }
  // Holes that are still parts go through it as well.
  for (const Found& object : objects) {
    for (const Part& part : object.object->parts) {
      if (part.role == PartRole::kNegative) {
        ingredients.Add(part, to_local * object.world * part.transform, Use::kCut, true);
      }
    }
  }
  auto combined = CombineGroups(ingredients.groups(), BooleanOperation::kMerge, progress);
  if (const auto* error = std::get_if<SolidError>(&combined)) {
    return ToCombineError(*error,
                          objects.at(std::min(error->group, objects.size() - 1)).object->id);
  }
  auto& mesh = std::get<SolidMesh>(combined);
  if (!mesh.mesh) {
    return CombineError{.kind = Kind::kNothingLeft};
  }
  return WithMesh(first, std::move(mesh), SourcesFor(ingredients, request),
                  to_local.Inverse().value_or(Matrix4()), progress);
}

// Joins surfaces at their openings.
std::variant<Part, CombineError> JoinSurfaces(const JoinRequest& request,
                                              const std::vector<Found>& objects,
                                              const JoinedParts& parts,
                                              const std::vector<Opening>& openings,
                                              const Part& first, const Matrix4& to_local,
                                              SolidProgress& progress, JoinReport& report) {
  const std::vector<OpeningPair> pairs = PairOpenings(openings, request.largest_gap);
  std::vector<bool> has_partner(objects.size(), false);
  std::vector<bool> is_joined(openings.size(), false);
  for (const OpeningPair& pair : pairs) {
    is_joined[pair.first] = true;
    is_joined[pair.second] = true;
    const std::size_t one = parts.objects[openings[pair.first].mesh];
    const std::size_t two = parts.objects[openings[pair.second].mesh];
    if (one != two) {
      has_partner[one] = true;
      has_partner[two] = true;
    }
  }
  for (std::size_t i = 0; i < openings.size(); ++i) {
    (is_joined[i] ? report.edges.joined : report.edges.left).push_back(openings[i].outline);
  }
  if (const auto error = WithoutPartner(objects, has_partner)) {
    return *error;
  }
  auto joined = JoinOpenings(parts.meshes, pairs, request.largest_move, progress);
  if (const auto* error = std::get_if<JoinError>(&joined)) {
    switch (*error) {
      case JoinError::kCrossing:
        return CombineError{.kind = Kind::kCrossing};
      case JoinError::kTooLong:
        return CombineError{.kind = Kind::kTooLarge};
      case JoinError::kCanceled:
        return CombineError{.kind = Kind::kCanceled};
      case JoinError::kFailed:
        break;
    }
    return CombineError{};
  }
  auto& result = std::get<JoinedOpenings>(joined);
  report.has_ledges = result.way == JoinedOpenings::Way::kStep;
  result.mesh.mesh = Moved(*result.mesh.mesh, to_local);
  if (!result.mesh.mesh) {
    return CombineError{};
  }
  std::vector<SurfaceSource> sources;
  if (request.painting.is_kept) {
    for (std::size_t i = 0; i < parts.parts.size(); ++i) {
      sources.push_back({.part = parts.parts[i],
                         .transform = to_local * parts.transforms[i],
                         .filament = {},
                         .has_attributes = true});
    }
  }
  return WithMesh(first, std::move(result.mesh), sources, to_local.Inverse().value_or(Matrix4()),
                  progress);
}

}  // namespace

std::variant<CombineResult, CombineError> JoinObjects(const Scene& scene,
                                                      const JoinRequest& request,
                                                      SolidProgress& progress) {
  std::vector<Found> objects;
  if (const auto base = Find(scene, request.base)) {
    objects.push_back(*base);
  }
  for (const InstanceId& id : request.others) {
    if (const auto other = Find(scene, id)) {
      objects.push_back(*other);
    }
  }
  if (objects.size() != request.others.size() + 1 || objects.size() < 2) {
    return CombineError{};
  }
  const Found& base = objects.front();
  const std::optional<JoinedParts> parts = PartsToJoin(objects);
  if (!parts || parts->parts.empty() || parts->objects.front() != 0) {
    return CombineError{};
  }
  const Part& first = *parts->parts.front();
  const std::optional<Matrix4> to_local = parts->transforms.front().Inverse();
  const std::optional<Matrix4> to_base = base.world.Inverse();
  if (!to_local || !to_base) {
    return CombineError{};
  }
  progress.StartStep(0, 1);
  const std::vector<Opening> openings = FindOpenings(parts->meshes);
  JoinReport report;
  auto joined =
      openings.empty()
          ? JoinSolids(scene, request, objects, *parts, first, *to_local, progress, report)
          : JoinSurfaces(request, objects, *parts, openings, first, *to_local, progress, report);
  if (progress.is_canceled()) {
    return CombineError{.kind = Kind::kCanceled};
  }
  if (auto* error = std::get_if<CombineError>(&joined)) {
    error->edges = std::move(report.edges);
    return *error;
  }

  Object result;
  result.id = request.new_id;
  result.name = base.object->name;
  result.file_data = base.object->file_data;
  result.instances = {base.object->instances[request.base.index]};
  result.parts.push_back(std::get<Part>(std::move(joined)));
  for (const Found& object : objects) {
    for (Part part : object.object->parts) {
      // Holes are already cut, unless the surfaces were open.
      if (part.role != PartRole::kNormal &&
          (part.role != PartRole::kNegative || !openings.empty())) {
        part.transform = *to_base * object.world * part.transform;
        result.parts.push_back(std::move(part));
      }
    }
  }
  std::vector<Object> added;
  added.push_back(std::move(result));
  CombineResult replaced = Replaced(scene, request.base, std::move(added),
                                    {request.others.begin(), request.others.end()});
  replaced.join = std::move(report);
  return replaced;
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
      Ingredients ingredients(scene, request.painting);
      ingredients.StartGroup();
      ingredients.Add(part, Matrix4(), Use::kSurface);
      ingredients.StartGroup();
      const std::optional<Matrix4> to_local = part.transform.Inverse();
      if (part.role == PartRole::kNormal && to_local) {
        const Bounds bounds = part.mesh->BoundsAfter(part.transform);
        for (std::size_t j = 0; j < object.parts.size(); ++j) {
          const Part& hole = object.parts[j];
          if (is_hole(object, j) && MayTouch(bounds, hole.mesh->BoundsAfter(hole.transform))) {
            ingredients.Add(hole, *to_local * hole.transform, Use::kCut);
          }
        }
      }
      if (ingredients.groups().back().added.empty()) {
        parts.push_back(part);
        continue;
      }
      auto combined = CombineGroups(ingredients.groups(), BooleanOperation::kSubtract, progress);
      if (const auto* error = std::get_if<SolidError>(&combined)) {
        return ToCombineError(*error, object.id);
      }
      is_cut = true;
      if (auto& mesh = std::get<SolidMesh>(combined); mesh.mesh) {
        const Matrix4 to_world = object.instances.empty()
                                     ? part.transform
                                     : object.instances.front().transform * part.transform;
        parts.push_back(
            WithMesh(part, std::move(mesh), SourcesFor(ingredients, request), to_world, progress));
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
  if (progress.is_canceled()) {
    return CombineError{.kind = Kind::kCanceled};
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
      const std::optional<MeshPlane> plane = PlaneForMesh(world, request.point, request.normal);
      if (!plane) {
        return CombineError{};
      }
      // Parts on one side don't have to be solid, and stay as they are.
      const PlaneSides sides = SidesOf(*part.mesh, *plane);
      if (!sides.is_cut()) {
        (sides.has_above ? above : below).parts.push_back(part);
        continue;
      }
      Ingredients ingredients(scene, request.painting);
      ingredients.StartGroup();
      ingredients.Add(part, Matrix4(), Use::kSurface);
      std::vector<SurfaceSource> sources = SourcesFor(ingredients, request);
      if (!sources.empty()) {
        sources.push_back(ingredients.NewSurface());  // On the plane.
      }
      auto split = SplitByPlane(ingredients.groups().front().added.front(),
                                plane->normal * (plane->height / Dot(plane->normal, plane->normal)),
                                plane->normal, progress);
      if (const auto* error = std::get_if<SolidError>(&split)) {
        return ToCombineError(*error, found->object->id);
      }
      auto& halves = std::get<SplitMesh>(split);
      if (halves.above.mesh) {
        above.parts.push_back(WithMesh(part, std::move(halves.above), sources, world, progress));
      }
      if (halves.below.mesh) {
        below.parts.push_back(WithMesh(part, std::move(halves.below), sources, world, progress));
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
  if (progress.is_canceled()) {
    return CombineError{.kind = Kind::kCanceled};
  }
  if (!has_cut) {
    return CombineError{.kind = Kind::kNoContact};
  }
  return result;
}

}  // namespace mulciber
