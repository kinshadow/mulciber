#include "core/document/combine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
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
  part.ForgetSettings();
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

// In cubic units of the mesh.
double VolumeInside(const Mesh& mesh) {
  if (mesh.vertices().empty()) {
    return 0;
  }
  // Measured from the mesh itself, so that the numbers stay small.
  const Vec3d start = ToDouble(mesh.vertices().front());
  double result = 0;
  for (const Triangle& triangle : mesh.triangles()) {
    const Vec3d a = ToDouble(mesh.vertices()[triangle[0]]) - start;
    const Vec3d b = ToDouble(mesh.vertices()[triangle[1]]) - start;
    const Vec3d c = ToDouble(mesh.vertices()[triangle[2]]) - start;
    result += Dot(a, Cross(b, c)) / 6;
  }
  return result;
}

// What the cutters leave of one part.
struct CutPart {
  bool is_cut = false;       // Otherwise they only touch it, or not even that.
  std::optional<Part> part;  // Nothing if none of it is left. Only if it is cut.
};

// `world` goes from the part.
std::variant<CutPart, SolidError> CutPartWith(const Scene& scene, const Part& part,
                                              const Matrix4& world,
                                              const std::vector<Found>& cutters,
                                              const SubtractFromAllRequest& request,
                                              SolidProgress& progress) {
  const std::optional<Matrix4> to_local = world.Inverse();
  if (!to_local) {
    return SolidError{};
  }
  const Bounds bounds = part.mesh->BoundsAfter(world);
  Ingredients ingredients(scene, request.painting);
  ingredients.StartGroup();
  ingredients.Add(part, Matrix4(), Use::kSurface);
  for (const Found& cutter : cutters) {
    if (MayTouch(bounds, cutter)) {
      ingredients.AddGroup(cutter, *to_local, Use::kCut);
    }
  }
  if (ingredients.groups().size() == 1) {
    return CutPart{};
  }
  auto combined = CombineGroups(ingredients.groups(), BooleanOperation::kSubtract, progress);
  if (const auto* error = std::get_if<SolidError>(&combined)) {
    return *error;
  }
  auto& mesh = std::get<SolidMesh>(combined);
  if (!mesh.mesh) {
    return CutPart{.is_cut = true, .part = {}};
  }
  // Faces that lie on each other may differ by rounding, which isn't an overlap.
  constexpr double kLeastVolume = 1e-3;  // In cubic millimeters.
  const double scale =
      std::abs(Dot(world.TransformVector({1, 0, 0}),
                   Cross(world.TransformVector({0, 1, 0}), world.TransformVector({0, 0, 1}))));
  const bool has_new_surface = std::ranges::any_of(
      mesh.origins, [](const SolidTriangle& triangle) { return triangle.mesh > 0; });
  if (!has_new_surface ||
      (VolumeInside(*part.mesh) - VolumeInside(*mesh.mesh)) * scale < kLeastVolume) {
    return CutPart{};
  }
  return CutPart{
      .is_cut = true,
      .part = WithMesh(part, std::move(mesh), SourcesFor(ingredients, request), world, progress)};
}

}  // namespace

std::variant<CombineResult, CombineError> SubtractFromAll(const Scene& scene,
                                                          const SubtractFromAllRequest& request,
                                                          SolidProgress& progress) {
  std::vector<Found> cutters;
  for (const InstanceId& id : request.cutters) {
    if (const auto cutter = Find(scene, id)) {
      cutters.push_back(*cutter);
    }
  }
  // Only what may be cut takes time.
  std::vector<InstanceId> targets;
  std::size_t step_count = 0;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const InstanceId id{object.id, i};
      if (std::ranges::find(request.cutters, id) != request.cutters.end()) {
        continue;
      }
      const Matrix4 world = scene.WorldTransform(object.instances[i]);
      if (std::ranges::any_of(object.parts, [&](const Part& part) {
            const Bounds bounds = part.mesh->BoundsAfter(world * part.transform);
            return part.role == PartRole::kNormal &&
                   std::ranges::any_of(
                       cutters, [&](const Found& cutter) { return MayTouch(bounds, cutter); });
          })) {
        targets.push_back(id);
        step_count += object.parts.size();
      }
    }
  }
  if (cutters.empty() || request.new_ids.size() < targets.size()) {
    return CombineError{};
  }
  CombineResult result{scene, {}};
  std::size_t step = 0;
  std::vector<Object> added;
  for (const InstanceId& id : targets) {
    const std::optional<Found> found = Find(scene, id);
    if (!found) {
      continue;
    }
    const Instance& copy = found->object->instances[id.index];
    const bool is_left_alone = copy.is_hidden || copy.is_locked;
    Object cut;
    cut.id = request.new_ids[added.size()];
    cut.name = found->object->name;
    cut.file_data = found->object->file_data;
    cut.instances = {copy};
    bool is_cut = false;
    for (const Part& part : found->object->parts) {
      progress.StartStep(step++, step_count);
      if (part.role != PartRole::kNormal || (is_left_alone && is_cut)) {
        cut.parts.push_back(part);
        continue;
      }
      auto outcome =
          CutPartWith(scene, part, found->world * part.transform, cutters, request, progress);
      if (const auto* error = std::get_if<SolidError>(&outcome)) {
        // The first group is the part.
        const bool is_about_part = error->kind == SolidError::Kind::kNotSolid && error->group == 0;
        if (is_about_part && is_left_alone) {
          is_cut = true;  // Nobody can tell.
          continue;
        }
        if (error->kind != SolidError::Kind::kNotSolid || is_about_part) {
          return ToCombineError(*error, id.object);
        }
        // Not all cutters may be near this part.
        const Bounds bounds = part.mesh->BoundsAfter(found->world * part.transform);
        std::vector<Found> near_by;
        std::ranges::copy_if(cutters, std::back_inserter(near_by),
                             [&](const Found& cutter) { return MayTouch(bounds, cutter); });
        return ToCombineError(*error, near_by.at(error->group - 1).object->id);
      }
      auto& left = std::get<CutPart>(outcome);
      is_cut |= left.is_cut;
      if (!left.is_cut) {
        cut.parts.push_back(part);
      } else if (left.part) {
        cut.parts.push_back(*std::move(left.part));
      }
    }
    if (!is_cut) {
      continue;
    }
    if (is_left_alone) {
      result.left_alone.push_back(id);
      continue;
    }
    if (std::ranges::none_of(cut.parts,
                             [](const Part& part) { return part.role == PartRole::kNormal; })) {
      return CombineError{.kind = Kind::kNothingLeft, .object = id.object};
    }
    result.cut.push_back(id);
    result.changed.insert({cut.id, 0});
    added.push_back(std::move(cut));
  }
  if (progress.is_canceled()) {
    return CombineError{.kind = Kind::kCanceled};
  }
  if (added.empty()) {
    return CombineError{.kind = Kind::kNoContact, .left_alone = std::move(result.left_alone)};
  }
  // Each one goes after the object that it was a copy of.
  std::vector<Object> objects;
  std::size_t next = 0;
  for (const Object& object : scene.objects) {
    objects.push_back(object);
    for (; next < added.size() && result.cut[next].object == object.id; ++next) {
      objects.push_back(std::move(added[next]));
    }
  }
  result.scene.objects = std::move(objects);
  Selection removed(result.cut.begin(), result.cut.end());
  if (!request.keeps_cutters) {
    removed.insert(request.cutters.begin(), request.cutters.end());
  }
  result.scene = Without(result.scene, removed);
  return result;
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

// What is between two of the solids.
struct Joint {
  std::size_t first = 0;  // Numbers of parts.
  std::size_t second = 0;
  FaceGaps gaps;
};

// All joints of part `second` with those before it. Adds them to `joints`.
std::optional<SolidError> AddJoints(const JoinedParts& parts, std::size_t second,
                                    double largest_gap, SolidProgress& progress,
                                    std::vector<Joint>& joints) {
  for (std::size_t first = 0; first < second; ++first) {
    if (parts.objects[first] == parts.objects[second]) {
      continue;
    }
    auto found = FillFaceGaps(*parts.meshes[first], *parts.meshes[second], largest_gap, progress);
    if (const auto* error = std::get_if<SolidError>(&found)) {
      return *error;
    }
    auto& gaps = std::get<FaceGaps>(found);
    if (!gaps.fillings.empty()) {
      joints.push_back({first, second, std::move(gaps)});
    }
  }
  return std::nullopt;
}

// The joints between all objects, one object after the other. If wanted, each is first moved so
// that its holes are in line with those before it.
std::variant<std::vector<Joint>, SolidError> FindJoints(const JoinRequest& request,
                                                        std::vector<Found>& objects,
                                                        JoinedParts& parts,
                                                        SolidProgress& progress) {
  std::vector<Joint> joints;
  for (std::size_t object = 1; object < objects.size(); ++object) {
    const std::size_t known = joints.size();
    const auto add = [&]() -> std::optional<SolidError> {
      for (std::size_t part = 0; part < parts.meshes.size(); ++part) {
        if (parts.objects[part] != object) {
          continue;
        }
        if (const auto error = AddJoints(parts, part, request.largest_gap, progress, joints)) {
          return error;
        }
      }
      return std::nullopt;
    };
    if (const auto error = add()) {
      return *error;
    }
    if (!request.lines_up_holes) {
      continue;
    }
    Vec3d sum;
    std::size_t count = 0;
    for (std::size_t i = known; i < joints.size(); ++i) {
      for (const HolePair& pair : joints[i].gaps.pairs) {
        sum = sum + pair.shift;
        ++count;
      }
    }
    if (count == 0 || Length(sum) == 0) {
      continue;
    }
    const Matrix4 move = Matrix4::Translation(sum * (1 / static_cast<double>(count)));
    objects[object].world = move * objects[object].world;
    for (std::size_t part = 0; part < parts.meshes.size(); ++part) {
      if (parts.objects[part] == object) {
        parts.transforms[part] = move * parts.transforms[part];
        parts.meshes[part] = Moved(*parts.meshes[part], move);
      }
    }
    joints.resize(known);
    if (const auto error = add()) {
      return *error;
    }
  }
  return joints;
}

void ReportHoles(const std::vector<Joint>& joints, const JoinedParts& parts,
                 const std::vector<InstanceId>& ids, JoinReport& report) {
  std::vector<JoinEdge>& edges = report.edges.list;
  for (const Joint& joint : joints) {
    const InstanceId first = ids[parts.objects[joint.first]];
    const InstanceId second = ids[parts.objects[joint.second]];
    for (const HolePair& pair : joint.gaps.pairs) {
      edges.push_back({pair.first.outline, first, edges.size() + 1});
      edges.push_back({pair.second.outline, second, edges.size() - 1});
      report.largest_shift_mm = std::max(report.largest_shift_mm, Length(pair.shift));
      // Round holes with different numbers of corners differ a little.
      constexpr double kSameArea = 0.03;
      report.sizes_differ |= std::abs(pair.first.area - pair.second.area) >
                             kSameArea * std::max(pair.first.area, pair.second.area);
    }
    for (const FaceHole& hole : joint.gaps.covered_in_first) {
      edges.push_back({hole.outline, first});
    }
    for (const FaceHole& hole : joint.gaps.covered_in_second) {
      edges.push_back({hole.outline, second});
    }
  }
}

// Merges solids and what is between them. The mesh is where `to_local` puts it.
std::variant<Part, CombineError> JoinSolids(const Scene& scene, const JoinRequest& request,
                                            const std::vector<InstanceId>& ids,
                                            std::vector<Found>& objects, JoinedParts& parts,
                                            const Part& first, const Matrix4& to_local,
                                            SolidProgress& progress, JoinReport& report) {
  auto found = FindJoints(request, objects, parts, progress);
  if (const auto* error = std::get_if<SolidError>(&found)) {
    return ToCombineError(*error, objects.front().object->id);
  }
  auto& joints = std::get<std::vector<Joint>>(found);
  std::vector<bool> has_partner(objects.size(), false);
  for (const Joint& joint : joints) {
    has_partner[parts.objects[joint.first]] = true;
    has_partner[parts.objects[joint.second]] = true;
    report.joined_faces += joint.gaps.fillings.size();
  }
  if (const auto error = WithoutPartner(objects, has_partner)) {
    return *error;
  }
  ReportHoles(joints, parts, ids, report);

  Ingredients ingredients(scene, request.painting);
  for (const Found& object : objects) {
    ingredients.AddGroup(object, to_local, Use::kSurface);
  }
  // Where the fillings begin among the meshes of the result.
  const auto first_filling = static_cast<std::uint32_t>(ingredients.Sources().size());
  ingredients.StartGroup();
  for (Joint& joint : joints) {
    for (MeshPtr& filling : joint.gaps.fillings) {
      ingredients.AddFilling(std::move(filling), to_local);
    }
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
  for (std::uint32_t i = 0; i < mesh.origins.size(); ++i) {
    if (mesh.origins[i].mesh >= first_filling) {
      report.added.push_back(i);
    }
  }
  return WithMesh(first, std::move(mesh), SourcesFor(ingredients, request),
                  to_local.Inverse().value_or(Matrix4()), progress);
}

// Joins surfaces at their openings.
std::variant<Part, CombineError> JoinSurfaces(const JoinRequest& request,
                                              const std::vector<InstanceId>& ids,
                                              const std::vector<Found>& objects,
                                              const JoinedParts& parts,
                                              const std::vector<Opening>& openings,
                                              const Part& first, const Matrix4& to_local,
                                              SolidProgress& progress, JoinReport& report) {
  const std::vector<OpeningPair> pairs =
      PairOpenings(openings, request.largest_gap, request.choice);
  std::vector<bool> has_partner(objects.size(), false);
  report.edges.are_openings = true;
  for (const Opening& opening : openings) {
    report.edges.list.push_back({opening.outline, ids[parts.objects[opening.mesh]]});
  }
  for (const OpeningPair& pair : pairs) {
    report.edges.list[pair.first].partner = pair.second;
    report.edges.list[pair.second].partner = pair.first;
    const std::size_t one = parts.objects[openings[pair.first].mesh];
    const std::size_t two = parts.objects[openings[pair.second].mesh];
    if (one != two) {
      has_partner[one] = true;
      has_partner[two] = true;
    }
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
  report.added = std::move(result.added);
  report.moved = std::move(result.moved);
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
  const Found base = objects.front();
  std::optional<JoinedParts> parts = PartsToJoin(objects);
  if (!parts || parts->parts.empty() || parts->objects.front() != 0) {
    return CombineError{};
  }
  const Part& first = *parts->parts.front();
  std::vector<InstanceId> ids = {request.base};
  ids.insert(ids.end(), request.others.begin(), request.others.end());
  const std::optional<Matrix4> to_local = parts->transforms.front().Inverse();
  const std::optional<Matrix4> to_base = base.world.Inverse();
  if (!to_local || !to_base) {
    return CombineError{};
  }
  progress.StartStep(0, 1);
  const std::vector<Opening> openings = FindOpenings(parts->meshes);
  JoinReport report;
  auto joined = openings.empty() ? JoinSolids(scene, request, ids, objects, *parts, first,
                                              *to_local, progress, report)
                                 : JoinSurfaces(request, ids, objects, *parts, openings, first,
                                                *to_local, progress, report);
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

Scene WithJoinColors(const CombineResult& result, const Color& added, const Color& moved) {
  Scene scene = result.scene;
  if (result.changed.empty() || (result.join.added.empty() && result.join.moved.empty())) {
    return scene;
  }
  const auto object = std::ranges::find(scene.objects, result.changed.begin()->object, &Object::id);
  if (object == scene.objects.end()) {
    return scene;
  }
  Part& part = object->parts.front();
  std::vector<SurfaceColors::Corners> marked;
  for (const auto& [triangles, color] :
       {std::pair(&result.join.added, added), std::pair(&result.join.moved, moved)}) {
    for (const std::uint32_t triangle : *triangles) {
      marked.push_back({triangle, {color, color, color}});
    }
  }
  std::ranges::sort(marked, {}, &SurfaceColors::Corners::triangle);
  const auto is_marked = [&](const auto& item) {
    return std::ranges::binary_search(marked, item.triangle, {}, &SurfaceColors::Corners::triangle);
  };
  SurfaceColors colors = part.surface ? *part.surface : SurfaceColors{};
  std::erase_if(colors.painted, is_marked);
  std::erase_if(colors.corners, is_marked);
  colors.corners.insert(colors.corners.end(), marked.begin(), marked.end());
  std::ranges::sort(colors.corners, {}, &SurfaceColors::Corners::triangle);
  part.surface = std::make_shared<const SurfaceColors>(std::move(colors));
  return scene;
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
