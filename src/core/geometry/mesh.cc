#include "core/geometry/mesh.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace mulciber {
namespace {

Vec3d Minimum(const Vec3d& a, const Vec3d& b) {
  return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}

Vec3d Maximum(const Vec3d& a, const Vec3d& b) {
  return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
}

}  // namespace

Bounds Bounds::MergedWith(const Bounds& other) const {
  return {Minimum(minimum, other.minimum), Maximum(maximum, other.maximum)};
}

Bounds Bounds::Transformed(const Matrix4& matrix) const {
  const Vec3d first = matrix.TransformPoint(minimum);
  Bounds result{first, first};
  for (const double x : {minimum.x, maximum.x}) {
    for (const double y : {minimum.y, maximum.y}) {
      for (const double z : {minimum.z, maximum.z}) {
        const Vec3d corner = matrix.TransformPoint({x, y, z});
        result = result.MergedWith({corner, corner});
      }
    }
  }
  return result;
}

Mesh::CreateResult Mesh::Create(std::vector<Vec3f> vertices, std::vector<Triangle> triangles) {
  if (vertices.empty() || triangles.empty()) {
    return MeshError::kEmpty;
  }
  constexpr std::size_t kMaxIndex = std::numeric_limits<std::uint32_t>::max();
  if (vertices.size() > kMaxIndex || triangles.size() > kMaxIndex / 3) {
    return MeshError::kTooLarge;
  }
  for (const Vec3f& v : vertices) {
    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) {
      return MeshError::kNotFinite;
    }
  }
  for (const Triangle& triangle : triangles) {
    if (std::ranges::max(triangle) >= vertices.size()) {
      return MeshError::kIndexOutOfRange;
    }
  }
  // The constructor is private, so std::make_shared can't be used.
  return std::shared_ptr<const Mesh>(new Mesh(std::move(vertices), std::move(triangles)));
}

Mesh::Mesh(std::vector<Vec3f> vertices, std::vector<Triangle> triangles)
    : vertices_(std::move(vertices)), triangles_(std::move(triangles)) {
  bounds_ = {ToDouble(vertices_.front()), ToDouble(vertices_.front())};
  for (const Vec3f& v : vertices_) {
    const Vec3d p = ToDouble(v);
    bounds_ = {Minimum(bounds_.minimum, p), Maximum(bounds_.maximum, p)};
  }
}

std::size_t Mesh::size_bytes() const {
  return vertices_.size() * sizeof(Vec3f) + triangles_.size() * sizeof(Triangle);
}

}  // namespace mulciber
