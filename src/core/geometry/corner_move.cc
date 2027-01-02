#include "core/geometry/corner_move.h"

#include <cstddef>

namespace mulciber {

void CornerMove::Add(const Vec3d& normal, double weight) {
  const std::array<double, 3> n = {normal.x, normal.y, normal.z};
  for (std::size_t i = 0; i < 3; ++i) {
    for (std::size_t j = 0; j < 3; ++j) {
      squares_.at(i).at(j) += weight * n.at(i) * n.at(j);
    }
  }
  sum_ = sum_ + normal * weight;
  weight_ += weight;
}

Vec3d CornerMove::Solve() const {
  const double length = Length(sum_);
  if (!(weight_ > 0) || !(length > 0)) {
    return {};
  }
  const Vec3d middle = sum_ * (1 / length);
  // The distances of all faces are right on average there. What is missing is found by least
  // squares. In directions that hardly matter to any face, it stays where it is.
  const double along = Dot(middle, Times(middle));
  const Vec3d first = middle * (along > 0 ? length / along : 1);
  const Vec3d missing = sum_ - Times(first);
  const double soft = weight_ * 1e-6;
  std::array<std::array<double, 4>, 3> rows = {};
  const std::array<double, 3> right = {missing.x, missing.y, missing.z};
  for (std::size_t i = 0; i < 3; ++i) {
    for (std::size_t j = 0; j < 3; ++j) {
      rows.at(i).at(j) = squares_.at(i).at(j) + (i == j ? soft : 0);
    }
    rows.at(i)[3] = right.at(i);
  }
  // Always positive on the diagonal, so no rows have to be swapped.
  for (std::size_t i = 0; i < 3; ++i) {
    for (std::size_t k = 0; k < 3; ++k) {
      if (k != i) {
        const double part = rows.at(k).at(i) / rows.at(i).at(i);
        for (std::size_t j = i; j < 4; ++j) {
          rows.at(k).at(j) -= part * rows.at(i).at(j);
        }
      }
    }
  }
  const Vec3d move =
      first + Vec3d{rows[0][3] / rows[0][0], rows[1][3] / rows[1][1], rows[2][3] / rows[2][2]};
  const double size = Length(move);
  return size > kFarthestCorner ? move * (kFarthestCorner / size) : move;
}

Vec3d CornerMove::Times(const Vec3d& v) const {
  const auto row = [&](const std::array<double, 3>& r) {
    return r[0] * v.x + r[1] * v.y + r[2] * v.z;
  };
  return {row(squares_[0]), row(squares_[1]), row(squares_[2])};
}

}  // namespace mulciber
