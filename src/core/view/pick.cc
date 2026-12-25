#include "core/view/pick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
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

// The distance to the nearest triangle, or `nearest` if none is nearer.
double NearestTriangle(const Ray& ray, const Mesh& mesh, double nearest) {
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
    }
  }
  return nearest;
}

}  // namespace

std::optional<PickHit> Pick(const Scene& scene, const Ray& ray) {
  double nearest = std::numeric_limits<double>::infinity();
  InstanceId hit;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const Matrix4 world = scene.WorldTransform(object.instances[i]);
      for (const Part& part : object.parts) {
        const std::optional<Matrix4> part_from_world = (world * part.transform).Inverse();
        if (!part_from_world) {
          continue;
        }
        const Ray local{part_from_world->TransformPoint(ray.origin),
                        part_from_world->TransformVector(ray.direction)};
        if (Meets(local, part.mesh->bounds(), nearest)) {
          const double distance = NearestTriangle(local, *part.mesh, nearest);
          if (distance < nearest) {
            nearest = distance;
            hit = {object.id, i};
          }
        }
      }
    }
  }
  if (!std::isfinite(nearest)) {
    return std::nullopt;
  }
  return PickHit{ray.origin + ray.direction * nearest, hit};
}

Selection FindInside(const Scene& scene, const Camera& camera, double aspect_ratio,
                     const ViewBox& box) {
  const Matrix4 view = camera.ViewMatrix();
  const double half_height = std::tan(camera.vertical_field_degrees / 2 * std::numbers::pi / 180);
  const double half_width = half_height * aspect_ratio;
  const auto is_inside = [&](const Matrix4& view_from_part, const Mesh& mesh) {
    return std::ranges::all_of(mesh.vertices(), [&](const Vec3f& vertex) {
      const Vec3d p = view_from_part.TransformPoint(ToDouble(vertex));
      if (p.z >= 0) {
        return false;  // Behind the camera.
      }
      const double x = (p.x / -p.z / half_width + 1) / 2;
      const double y = (1 - p.y / -p.z / half_height) / 2;
      return x >= box.left && x <= box.right && y >= box.top && y <= box.bottom;
    });
  };
  Selection result;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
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
