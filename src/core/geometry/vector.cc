#include "core/geometry/vector.h"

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
