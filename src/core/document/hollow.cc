#include "core/document/hollow.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "core/document/combine.h"
#include "core/document/screw_place.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

CavityError ToCavityError(const SolidError& error) {
  switch (error.kind) {
    case SolidError::Kind::kNotSolid:
      return CavityError::kNotSolid;
    case SolidError::Kind::kCanceled:
      return CavityError::kCanceled;
    default:
      return CavityError::kFailed;
  }
}

const Object* FindObject(const Scene& scene, const InstanceId& copy) {
  const auto object = std::ranges::find(scene.objects, copy.object, &Object::id);
  return object == scene.objects.end() || copy.index >= object->instances.size() ? nullptr
                                                                                 : &*object;
}

// Where a line from `start` meets a mesh, in order. A line through an edge may count twice.
std::vector<double> Meetings(const Mesh& mesh, const Matrix4& world, const Vec3d& start,
                             const Vec3d& direction) {
  std::vector<double> result;
  std::vector<Vec3d> places;
  places.reserve(mesh.vertices().size());
  for (const Vec3f& vertex : mesh.vertices()) {
    places.push_back(world.TransformPoint(ToDouble(vertex)) - start);
  }
  for (const Triangle& t : mesh.triangles()) {
    const Vec3d& a = places[t[0]];
    const Vec3d& b = places[t[1]];
    const Vec3d& c = places[t[2]];
    const std::array sides = {Dot(Cross(a, b), direction), Dot(Cross(b, c), direction),
                              Dot(Cross(c, a), direction)};
    const auto [least, most] = std::ranges::minmax(sides);
    const double slope = Dot(Cross(b - a, c - a), direction);
    if (slope == 0 || (least < 0 && most > 0)) {
      continue;
    }
    if (const double along = Dot(Cross(b - a, c - a), a) / slope; along > 0) {
      result.push_back(along);
    }
  }
  std::ranges::sort(result);
  return result;
}

// A little into the cavity, but not out of its other side.
std::optional<double> DepthFor(const ObjectCavity& cavity, const DrainHole& hole, double width_mm,
                               double longest_mm) {
  const std::vector<double> meetings =
      Meetings(*cavity.space.mesh, cavity.world, hole.point, hole.outward * -1);
  if (meetings.empty() || meetings.front() > longest_mm) {
    return std::nullopt;
  }
  constexpr double kSame = 1e-3;
  const auto end = std::ranges::find_if(
      meetings, [&](double along) { return along > meetings.front() + kSame; });
  const double space = end == meetings.end() ? 0 : *end - meetings.front();
  return meetings.front() + std::min(width_mm / 2, space / 2);
}

}  // namespace

std::variant<ObjectCavity, CavityError> FindCavity(const Scene& scene, const InstanceId& copy,
                                                   double wall_mm, SolidProgress& progress) {
  const Object* object = FindObject(scene, copy);
  if (object == nullptr) {
    return CavityError::kFailed;
  }
  // Around the middle of the object, since meshes are less exact far away from it.
  const auto bounds = scene.WorldBounds({copy});
  if (!bounds) {
    return CavityError::kFailed;
  }
  const Matrix4 world = Matrix4::Translation(bounds->center());
  const Matrix4 to_local = Matrix4::Translation(bounds->center() * -1) *
                           scene.WorldTransform(object->instances[copy.index]);
  SolidGroup group;
  for (const Part& part : object->parts) {
    if (part.role == PartRole::kNormal) {
      group.added.push_back({part.mesh, to_local * part.transform});
    } else if (part.role == PartRole::kNegative) {
      group.removed.push_back({part.mesh, to_local * part.transform});
    }
  }
  progress.StartStep(0, 1);
  auto whole = CombineGroups({group}, BooleanOperation::kMerge, progress);
  if (const auto* error = std::get_if<SolidError>(&whole)) {
    return ToCavityError(*error);
  }
  const MeshPtr mesh = std::get<SolidMesh>(whole).mesh;
  if (!mesh) {
    return CavityError::kNoRoom;
  }
  progress.StartStep(0, 1);
  auto space = MakeCavity(*mesh, wall_mm, progress);
  if (const auto* error = std::get_if<CavityError>(&space)) {
    return *error;
  }
  return ObjectCavity{copy, std::get<Cavity>(std::move(space)), mesh, world};
}

DrainHole DrainAtBottom(const ObjectCavity& cavity) {
  // On a flat bottom, the middle. If that isn't below the cavity, the nearest place that is.
  constexpr double kFlat = 0.1;
  std::vector<Vec3d> places;
  for (const Vec3f& vertex : cavity.space.mesh->vertices()) {
    places.push_back(cavity.world.TransformPoint(ToDouble(vertex)));
  }
  const double lowest = std::ranges::min_element(places, {}, &Vec3d::z)->z;
  std::erase_if(places, [&](const Vec3d& p) { return p.z > lowest + kFlat; });
  Bounds bounds{places.front(), places.front()};
  for (const Vec3d& p : places) {
    bounds = bounds.MergedWith({p, p});
  }
  Vec3d best = bounds.center();
  const std::vector<double> above =
      Meetings(*cavity.space.mesh, cavity.world, {best.x, best.y, lowest - 1}, {0, 0, 1});
  if (above.empty() || above.front() > 1 + 2 * kFlat) {
    const auto distance = [&](const Vec3d& p) { return Length(p - bounds.center()); };
    best = *std::ranges::min_element(places, {}, distance);
  }
  const Vec3d down{0, 0, -1};
  const Vec3d start{best.x, best.y, lowest};
  const std::vector<double> below = Meetings(*cavity.whole, cavity.world, start, down);
  return {start + down * (below.empty() ? 0 : below.front()), down};
}

std::optional<double> DrainDepth(const ObjectCavity& cavity, const DrainHole& hole,
                                 double longest_mm) {
  return DepthFor(cavity, hole, 0, longest_mm);
}

std::variant<Scene, CavityError> WithCavity(const Scene& scene, const ObjectCavity& cavity,
                                            const HollowRequest& request, SolidProgress& progress) {
  const Object* object = FindObject(scene, cavity.copy);
  const std::optional<Matrix4> to_object =
      object == nullptr ? std::nullopt
                        : scene.WorldTransform(object->instances[cavity.copy.index]).Inverse();
  const std::optional<Matrix4> from_world = cavity.world.Inverse();
  if (!to_object || !from_world) {
    return CavityError::kFailed;
  }
  SolidGroup taken{.added = {{cavity.space.mesh, Matrix4()}}, .removed = {}};
  const double width = request.drain_width_mm;
  for (const DrainHole& drain : request.drains) {
    const auto depth = DepthFor(cavity, drain, width, request.longest_drain_mm);
    if (!depth) {
      continue;
    }
    // Begins a little outside, where the surface may be higher than in the middle.
    Primitive rod = DefaultPrimitive(PrimitiveShape::kCylinder);
    rod.size = {width, width, *depth + width / 2};
    taken.added.push_back(
        {MakePrimitive(Corrected(rod)), *from_world * ScrewToWorld({drain.point, drain.outward}) *
                                            Matrix4::Translation({0, 0, -*depth})});
  }
  progress.StartStep(0, 1);
  auto cutter = CombineGroups({taken}, BooleanOperation::kMerge, progress);
  if (const auto* error = std::get_if<SolidError>(&cutter)) {
    return ToCavityError(*error);
  }
  // Taken out like any other hole. Holes that the object has stay what they are.
  Scene with_hole = scene;
  const auto changed = std::ranges::find(with_hole.objects, cavity.copy.object, &Object::id);
  Part hole;
  hole.role = PartRole::kNegative;
  hole.mesh = std::get<SolidMesh>(cutter).mesh;
  hole.transform = *to_object * cavity.world;
  changed->parts.push_back(std::move(hole));
  auto cut = CutHoles(
      with_hole, {.objects = {cavity.copy.object}, .part = changed->parts.size() - 1}, progress);
  if (const auto* error = std::get_if<CombineError>(&cut)) {
    return error->kind == CombineError::Kind::kCanceled   ? CavityError::kCanceled
           : error->kind == CombineError::Kind::kNotSolid ? CavityError::kNotSolid
                                                          : CavityError::kFailed;
  }
  return std::get<CombineResult>(std::move(cut)).scene;
}

}  // namespace mulciber
