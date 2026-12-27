#include "core/geometry/surface_fit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace mulciber {
namespace {

// The sum of the products of the parts of vectors. Symmetric.
struct Moments {
  double xx = 0;
  double xy = 0;
  double xz = 0;
  double yy = 0;
  double yz = 0;
  double zz = 0;

  void Add(const Vec3d& v) {
    xx += v.x * v.x;
    xy += v.x * v.y;
    xz += v.x * v.z;
    yy += v.y * v.y;
    yz += v.y * v.z;
    zz += v.z * v.z;
  }
};

struct Axes {
  std::array<double, 3> values;  // From small to large.
  std::array<Vec3d, 3> vectors;
};

// The eigenvectors, by turning two axes at a time until nothing is left beside the diagonal.
Axes AxesOf(const Moments& m) {
  std::array<std::array<double, 3>, 3> a = {
      {{m.xx, m.xy, m.xz}, {m.xy, m.yy, m.yz}, {m.xz, m.yz, m.zz}}};
  std::array<std::array<double, 3>, 3> v = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  constexpr int kMaxSweeps = 30;
  for (int sweep = 0; sweep < kMaxSweeps; ++sweep) {
    const double beside = std::abs(a[0][1]) + std::abs(a[0][2]) + std::abs(a[1][2]);
    if (beside <= 1e-15 * (std::abs(a[0][0]) + std::abs(a[1][1]) + std::abs(a[2][2]))) {
      break;
    }
    for (const auto& [p, q] : {std::pair<std::size_t, std::size_t>{0, 1}, {0, 2}, {1, 2}}) {
      if (a.at(p).at(q) == 0) {
        continue;
      }
      const double half = (a.at(q).at(q) - a.at(p).at(p)) / (2 * a.at(p).at(q));
      const double t = std::copysign(1.0, half) / (std::abs(half) + std::hypot(half, 1.0));
      const double c = 1 / std::hypot(t, 1.0);
      const double s = t * c;
      for (std::size_t k = 0; k < 3; ++k) {
        const double kp = a.at(k).at(p);
        const double kq = a.at(k).at(q);
        a.at(k).at(p) = c * kp - s * kq;
        a.at(k).at(q) = s * kp + c * kq;
      }
      for (std::size_t k = 0; k < 3; ++k) {
        const double pk = a.at(p).at(k);
        const double qk = a.at(q).at(k);
        a.at(p).at(k) = c * pk - s * qk;
        a.at(q).at(k) = s * pk + c * qk;
      }
      for (std::size_t k = 0; k < 3; ++k) {
        const double kp = v.at(k).at(p);
        const double kq = v.at(k).at(q);
        v.at(k).at(p) = c * kp - s * kq;
        v.at(k).at(q) = s * kp + c * kq;
      }
    }
  }
  std::array<std::size_t, 3> order = {0, 1, 2};
  std::ranges::sort(order, {}, [&](std::size_t i) { return a.at(i).at(i); });
  Axes result{};
  for (std::size_t i = 0; i < 3; ++i) {
    const std::size_t from = order.at(i);
    result.values.at(i) = a.at(from).at(from);
    result.vectors.at(i) = {v[0].at(from), v[1].at(from), v[2].at(from)};
  }
  return result;
}

Vec3d Middle(std::span<const Vec3d> points) {
  Vec3d sum;
  for (const Vec3d& point : points) {
    sum = sum + point;
  }
  return sum * (1 / static_cast<double>(points.size()));
}

// Solves for as many unknowns as there are rows. The last column is the right side. False if there
// isn't one solution.
template <std::size_t N>
bool Solve(std::array<std::array<double, N + 1>, N>& rows, std::array<double, N>& result) {
  double largest = 0;
  for (std::size_t i = 0; i < N; ++i) {
    largest = std::max(largest, std::abs(rows.at(i).at(i)));
  }
  for (std::size_t column = 0; column < N; ++column) {
    std::size_t best = column;
    for (std::size_t row = column + 1; row < N; ++row) {
      if (std::abs(rows.at(row).at(column)) > std::abs(rows.at(best).at(column))) {
        best = row;
      }
    }
    if (std::abs(rows.at(best).at(column)) <= 1e-13 * largest) {
      return false;
    }
    std::swap(rows.at(best), rows.at(column));
    for (std::size_t row = 0; row < N; ++row) {
      if (row == column) {
        continue;
      }
      const double factor = rows.at(row).at(column) / rows.at(column).at(column);
      for (std::size_t k = column; k <= N; ++k) {
        rows.at(row).at(k) -= factor * rows.at(column).at(k);
      }
    }
  }
  for (std::size_t i = 0; i < N; ++i) {
    result.at(i) = rows.at(i).at(N) / rows.at(i).at(i);
  }
  return true;
}

// Adds an equation to the sums for the least squares.
template <std::size_t N>
void AddEquation(std::array<std::array<double, N + 1>, N>& rows, const std::array<double, N>& left,
                 double right) {
  for (std::size_t i = 0; i < N; ++i) {
    for (std::size_t k = 0; k < N; ++k) {
      rows.at(i).at(k) += left.at(i) * left.at(k);
    }
    rows.at(i).at(N) += left.at(i) * right;
  }
}

}  // namespace

std::optional<FittedPlane> FitPlane(std::span<const Vec3d> points) {
  if (points.size() < 3) {
    return std::nullopt;
  }
  const Vec3d middle = Middle(points);
  Moments moments;
  for (const Vec3d& point : points) {
    moments.Add(point - middle);
  }
  const Axes axes = AxesOf(moments);
  if (axes.values[1] <= 1e-12 * axes.values[2]) {
    return std::nullopt;
  }
  return FittedPlane{middle, axes.vectors[0]};
}

Vec3d SquareToAll(std::span<const Vec3d> directions) {
  Moments moments;
  for (const Vec3d& direction : directions) {
    moments.Add(direction);
  }
  return AxesOf(moments).vectors[0];
}

std::optional<FittedCylinder> FitCylinder(std::span<const Vec3d> points, const Vec3d& axis) {
  if (points.size() < 6) {
    return std::nullopt;
  }
  const Vec3d middle = Middle(points);
  FittedCylinder result{middle, Normalized(axis), 0};
  constexpr int kSteps = 8;
  for (int step = 0; step <= kSteps; ++step) {
    const Vec3d& z = result.axis;
    const Vec3d x =
        Normalized(std::abs(z.x) < 0.7 ? Cross(z, Vec3d{1, 0, 0}) : Cross(z, Vec3d{0, 1, 0}));
    const Vec3d y = Cross(z, x);
    if (step == 0) {
      // First only the circle, which can be found without a guess: seen along the axis,
      // u² + v² = 2au + 2bv + c.
      std::array<std::array<double, 4>, 3> rows{};
      for (const Vec3d& point : points) {
        const double u = Dot(point - middle, x);
        const double v = Dot(point - middle, y);
        AddEquation<3>(rows, {2 * u, 2 * v, 1}, u * u + v * v);
      }
      std::array<double, 3> circle{};
      if (!Solve<3>(rows, circle)) {
        return std::nullopt;
      }
      const double square = circle[2] + circle[0] * circle[0] + circle[1] * circle[1];
      if (!(square > 0)) {
        return std::nullopt;
      }
      result.point = middle + x * circle[0] + y * circle[1];
      result.radius = std::sqrt(square);
      continue;
    }
    // Then all together, a little better each time: the place, the way it leans, and the radius.
    std::array<std::array<double, 6>, 5> rows{};
    for (const Vec3d& point : points) {
      const Vec3d outward = result.Outward(point);
      const double length = Length(outward);
      if (length <= 1e-9 * result.radius) {
        continue;
      }
      const double u = Dot(outward, x) / length;
      const double v = Dot(outward, y) / length;
      // In parts of the radius, so that all unknowns are about as large.
      const double height = Dot(point - result.point, z) / result.radius;
      AddEquation<5>(rows, {u, v, u * height, v * height, 1}, length - result.radius);
    }
    std::array<double, 5> change{};
    if (!Solve<5>(rows, change)) {
      return std::nullopt;
    }
    result.point = result.point + x * change[0] + y * change[1];
    result.axis = Normalized(z + x * (change[2] / result.radius) + y * (change[3] / result.radius));
    result.radius += change[4];
    if (!std::isfinite(result.radius) || result.radius <= 0) {
      return std::nullopt;
    }
    double largest = 0;
    for (const double value : change) {
      largest = std::max(largest, std::abs(value));
    }
    if (largest <= 1e-9 * result.radius) {
      break;
    }
  }
  // Beside the points, since the axis may have been leaning.
  result.point = result.point + result.axis * Dot(middle - result.point, result.axis);
  return result;
}

}  // namespace mulciber
