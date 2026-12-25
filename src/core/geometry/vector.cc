#include "core/geometry/vector.h"

#include <cmath>

namespace mulciber {

Matrix4 Matrix4::Translation(const Vec3d& offset) {
  Matrix4 result;
  result.at(0, 3) = offset.x;
  result.at(1, 3) = offset.y;
  result.at(2, 3) = offset.z;
  return result;
}

Vec3d Matrix4::TransformPoint(const Vec3d& p) const {
  return {at(0, 0) * p.x + at(0, 1) * p.y + at(0, 2) * p.z + at(0, 3),
          at(1, 0) * p.x + at(1, 1) * p.y + at(1, 2) * p.z + at(1, 3),
          at(2, 0) * p.x + at(2, 1) * p.y + at(2, 2) * p.z + at(2, 3)};
}

Vec3d Matrix4::TransformVector(const Vec3d& v) const {
  return TransformPoint(v) - TransformPoint({0, 0, 0});
}

std::optional<Matrix4> Matrix4::Inverse() const {
  const Vec3d x{at(0, 0), at(1, 0), at(2, 0)};
  const Vec3d y{at(0, 1), at(1, 1), at(2, 1)};
  const Vec3d z{at(0, 2), at(1, 2), at(2, 2)};
  const Vec3d offset{at(0, 3), at(1, 3), at(2, 3)};
  const double determinant = Dot(x, Cross(y, z));
  if (determinant == 0 || !std::isfinite(1 / determinant)) {
    return std::nullopt;
  }
  Matrix4 result;
  std::size_t row = 0;
  for (const Vec3d& unscaled : {Cross(y, z), Cross(z, x), Cross(x, y)}) {
    const Vec3d axis = unscaled * (1 / determinant);
    result.at(row, 0) = axis.x;
    result.at(row, 1) = axis.y;
    result.at(row, 2) = axis.z;
    result.at(row, 3) = -Dot(axis, offset);
    ++row;
  }
  return result;
}

Matrix4 operator*(const Matrix4& a, const Matrix4& b) {
  Matrix4 result;
  for (std::size_t column = 0; column < 4; ++column) {
    for (std::size_t row = 0; row < 4; ++row) {
      double sum = 0;
      for (std::size_t i = 0; i < 4; ++i) {
        sum += a.at(row, i) * b.at(i, column);
      }
      result.at(row, column) = sum;
    }
  }
  return result;
}

}  // namespace mulciber
