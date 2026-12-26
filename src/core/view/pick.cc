#include "core/view/pick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <span>
#include <utility>

namespace mulciber {
namespace {

// Distances are in lengths of `ray.direction`, which doesn't have length 1 inside a scaled part.
bool Meets(const Ray& ray, const Bounds& bounds, double nearest) {
  double enter = 0;
  double leave = nearest;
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
  Triangle triangle{};
};

// The nearest triangle that is nearer than `nearest`, if there is one.
std::optional<TriangleHit> NearestTriangle(const Ray& ray, const Mesh& mesh, double nearest) {
  std::optional<TriangleHit> result;
  const std::span<const Vec3f> vertices = mesh.vertices();
  for (const Triangle& triangle : mesh.triangles()) {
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
    if (t > 0 && t < nearest) {
      nearest = t;
      result = {t, triangle};
    }
  }
  return result;
}

}  // namespace

std::optional<PickHit> Pick(const Scene& scene, const Ray& ray, const Selection& hidden) {
  double nearest = std::numeric_limits<double>::infinity();
  InstanceId hit;
  Vec3d normal;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (hidden.contains({object.id, i})) {
        continue;
      }
      const Matrix4 world = scene.WorldTransform(object.instances[i]);
      for (const Part& part : object.parts) {
        const std::optional<Matrix4> part_from_world = (world * part.transform).Inverse();
        if (!part_from_world) {
          continue;
        }
        const Ray local{part_from_world->TransformPoint(ray.origin),
                        part_from_world->TransformVector(ray.direction)};
        if (Meets(local, part.mesh->bounds(), nearest)) {
          if (const auto found = NearestTriangle(local, *part.mesh, nearest)) {
            nearest = found->distance;
            hit = {object.id, i};
            const auto corner = [&](std::size_t index) {
              return (world * part.transform)
                  .TransformPoint(ToDouble(part.mesh->vertices()[found->triangle.at(index)]));
            };
            normal = Cross(corner(1) - corner(0), corner(2) - corner(0));
          }
        }
      }
    }
  }
  if (!std::isfinite(nearest)) {
    return std::nullopt;
  }
  // Mirrored objects and faulty meshes have triangles that face the other way.
  normal = Normalized(normal) * (Dot(normal, ray.direction) > 0 ? -1 : 1);
  return PickHit{ray.origin + ray.direction * nearest, hit, normal};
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
