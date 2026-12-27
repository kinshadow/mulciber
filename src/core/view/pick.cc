#include "core/view/pick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>

namespace mulciber {
namespace {

// Part of a ray. Distances are in lengths of its direction, which doesn't have length 1 inside a
// scaled part.
struct Stretch {
  double start = 0;
  double end = std::numeric_limits<double>::infinity();
};

// What `cut` leaves of a ray. The end is before the start if that is nothing.
Stretch LeftOf(const Ray& ray, const Cut& cut) {
  Stretch result;
  const double height = cut.HeightOf(ray.origin);
  const double climb = Dot(cut.normal, ray.direction);
  if (climb < 0) {
    result.start = std::max(0.0, -height / climb);
  } else if (climb > 0) {
    result.end = -height / climb;
  } else if (height > 0) {
    result.end = -1;
  }
  return result;
}

bool Meets(const Ray& ray, const Bounds& bounds, const Stretch& allowed) {
  double enter = allowed.start;
  double leave = allowed.end;
  const std::array origin = {ray.origin.x, ray.origin.y, ray.origin.z};
  const std::array direction = {ray.direction.x, ray.direction.y, ray.direction.z};
  const std::array minimum = {bounds.minimum.x, bounds.minimum.y, bounds.minimum.z};
  const std::array maximum = {bounds.maximum.x, bounds.maximum.y, bounds.maximum.z};
  for (std::size_t i = 0; i < 3; ++i) {
    if (direction[i] == 0) {
      if (origin[i] < minimum[i] || origin[i] > maximum[i]) {
        return false;
      }
      continue;
    }
    double first = (minimum[i] - origin[i]) / direction[i];
    double second = (maximum[i] - origin[i]) / direction[i];
    if (first > second) {
      std::swap(first, second);
    }
    enter = std::max(enter, first);
    leave = std::min(leave, second);
  }
  return enter <= leave;
}

struct TriangleHit {
  double distance = 0;
  std::size_t triangle = 0;
  bool is_from_inside = false;
};

// The nearest triangle in `allowed`, if there is one.
std::optional<TriangleHit> NearestTriangle(const Ray& ray, const Mesh& mesh,
                                           const Stretch& allowed) {
  std::optional<TriangleHit> result;
  double nearest = allowed.end;
  const std::span<const Vec3f> vertices = mesh.vertices();
  const std::span<const Triangle> triangles = mesh.triangles();
  for (std::size_t i = 0; i < triangles.size(); ++i) {
    const Triangle& triangle = triangles[i];
    const Vec3d a = ToDouble(vertices[triangle[0]]);
    const Vec3d ab = ToDouble(vertices[triangle[1]]) - a;
    const Vec3d ac = ToDouble(vertices[triangle[2]]) - a;
    // Solves origin + t * direction = a + u * ab + v * ac.
    const Vec3d p = Cross(ray.direction, ac);
    const double determinant = Dot(ab, p);
    if (determinant == 0) {
      continue;
    }
    const Vec3d from_a = ray.origin - a;
    const double u = Dot(from_a, p) / determinant;
    if (u < 0 || u > 1) {
      continue;
    }
    const Vec3d q = Cross(from_a, ab);
    const double v = Dot(ray.direction, q) / determinant;
    if (v < 0 || u + v > 1) {
      continue;
    }
    const double t = Dot(ac, q) / determinant;
    if (t > allowed.start && t < nearest) {
      nearest = t;
      result = {t, i, determinant < 0};
    }
  }
  return result;
}

}  // namespace

std::optional<PickHit> Pick(const Scene& scene, const Ray& ray, const Selection& hidden,
                            const std::optional<Cut>& cut) {
  const Stretch allowed = cut ? LeftOf(ray, *cut) : Stretch{};
  // Only then can a cut be seen: it is between the start of the ray and what is left.
  const bool meets_cut = cut && allowed.start > 0;
  double nearest = allowed.end;
  PickHit hit;
  bool is_found = false;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (hidden.contains({object.id, i})) {
        continue;
      }
      const Matrix4 world = scene.WorldTransform(object.instances[i]);
      for (std::size_t j = 0; j < object.parts.size(); ++j) {
        const Part& part = object.parts[j];
        const std::optional<Matrix4> part_from_world = (world * part.transform).Inverse();
        if (!part_from_world) {
          continue;
        }
        const Ray local{part_from_world->TransformPoint(ray.origin),
                        part_from_world->TransformVector(ray.direction)};
        // To know whether the cut goes through this part, its first surface is needed, even if
        // another part is nearer.
        const bool may_be_cut = meets_cut && part.role == PartRole::kNormal;
        const Stretch searched{allowed.start, may_be_cut ? allowed.end : nearest};
        if (!Meets(local, part.mesh->bounds(), searched)) {
          continue;
        }
        const auto found = NearestTriangle(local, *part.mesh, searched);
        if (!found) {
          continue;
        }
        const bool is_on_cut = may_be_cut && found->is_from_inside;
        const double distance = is_on_cut ? allowed.start : found->distance;
        if (distance >= nearest) {
          continue;
        }
        nearest = distance;
        is_found = true;
        const auto corner = [&](std::size_t index) {
          const std::uint32_t vertex = part.mesh->triangles()[found->triangle].at(index);
          return (world * part.transform).TransformPoint(ToDouble(part.mesh->vertices()[vertex]));
        };
        hit = {
            .point = {},
            .instance = {object.id, i},
            .normal = is_on_cut ? cut->normal : Cross(corner(1) - corner(0), corner(2) - corner(0)),
            .part = j,
            .triangle = found->triangle,
            .is_on_cut = is_on_cut};
      }
    }
  }
  if (!is_found) {
    return std::nullopt;
  }
  hit.point = ray.origin + ray.direction * nearest;
  // Mirrored objects and faulty meshes have triangles that face the other way.
  hit.normal = Normalized(hit.normal) * (Dot(hit.normal, ray.direction) > 0 ? -1 : 1);
  return hit;
}

Selection FindInside(const Scene& scene, const Camera& camera, double aspect_ratio,
                     const ViewBox& box, const Selection& hidden) {
  const Matrix4 view = camera.ViewMatrix();
  const auto is_inside = [&](const Matrix4& view_from_part, const Mesh& mesh) {
    return std::ranges::all_of(mesh.vertices(), [&](const Vec3f& vertex) {
      const auto seen = camera.Seen(view_from_part.TransformPoint(ToDouble(vertex)), aspect_ratio);
      return seen && seen->x >= box.left && seen->x <= box.right && seen->y >= box.top &&
             seen->y <= box.bottom;
    });
  };
  Selection result;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (hidden.contains({object.id, i})) {
        continue;
      }
      const Matrix4 view_from_object = view * scene.WorldTransform(object.instances[i]);
      if (std::ranges::all_of(object.parts, [&](const Part& part) {
            return is_inside(view_from_object * part.transform, *part.mesh);
          })) {
        result.insert({object.id, i});
      }
    }
  }
  return result;
}

}  // namespace mulciber
