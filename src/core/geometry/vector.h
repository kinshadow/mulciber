#ifndef MULCIBER_CORE_GEOMETRY_VECTOR_H_
#define MULCIBER_CORE_GEOMETRY_VECTOR_H_

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

namespace mulciber {

// A position as meshes store it, in millimeters.
struct Vec3f {
  float x = 0;
  float y = 0;
  float z = 0;

  friend bool operator==(const Vec3f&, const Vec3f&) = default;
};

// For calculations.
struct Vec3d {
  double x = 0;
  double y = 0;
  double z = 0;

  friend bool operator==(const Vec3d&, const Vec3d&) = default;
  friend Vec3d operator+(const Vec3d& a, const Vec3d& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
  }
  friend Vec3d operator-(const Vec3d& a, const Vec3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
  }
  friend Vec3d operator*(const Vec3d& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
};

inline Vec3d ToDouble(const Vec3f& v) { return {v.x, v.y, v.z}; }

inline Vec3f ToFloat(const Vec3d& v) {
  return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

inline double Dot(const Vec3d& a, const Vec3d& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline Vec3d Cross(const Vec3d& a, const Vec3d& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline double Length(const Vec3d& v) { return std::sqrt(Dot(v, v)); }

// `v` must not be zero.
inline Vec3d Normalized(const Vec3d& v) { return v * (1.0 / Length(v)); }

// Multiplies column vectors. Stored column by column, as graphics APIs expect.
class Matrix4 {
 public:
  // The identity.
  Matrix4() = default;

  static Matrix4 Translation(const Vec3d& offset);

  double& at(std::size_t row, std::size_t column) { return values_[column * 4 + row]; }
  double at(std::size_t row, std::size_t column) const { return values_[column * 4 + row]; }

  // For matrices without perspective.
  Vec3d TransformPoint(const Vec3d& p) const;

  // Like TransformPoint, but for a direction, which moving doesn't change.
  Vec3d TransformVector(const Vec3d& v) const;

  // For matrices without perspective. Nothing if this one flattens space, and so can't be undone.
  std::optional<Matrix4> Inverse() const;

  friend Matrix4 operator*(const Matrix4& a, const Matrix4& b);
  friend bool operator==(const Matrix4&, const Matrix4&) = default;

 private:
  std::array<double, 16> values_ = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_VECTOR_H_
