#include "core/view/picture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>

namespace mulciber {
namespace {

// Each pixel is the average of this many in both directions, so that edges are smooth.
constexpr int kFiner = 2;

struct Sample {
  double depth = -std::numeric_limits<double>::infinity();  // Larger is nearer.
  std::array<float, 3> color{};
};

class Drawing {
 public:
  explicit Drawing(int size)
      : size_(size * kFiner),
        samples_(static_cast<std::size_t>(size_) * static_cast<std::size_t>(size_)) {}

  int size() const { return size_; }

  // Corners have x to the right and y down in samples, and z toward the viewer.
  void AddTriangle(const std::array<Vec3d, 3>& corners, const std::array<float, 3>& color) {
    const auto& [a, b, c] = corners;
    const double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (area == 0) {
      return;
    }
    const auto clamped = [this](double value) {
      return static_cast<int>(std::clamp(value, 0.0, static_cast<double>(size_ - 1)));
    };
    const int right = clamped(std::max({a.x, b.x, c.x}));
    const int bottom = clamped(std::max({a.y, b.y, c.y}));
    for (int y = clamped(std::min({a.y, b.y, c.y})); y <= bottom; ++y) {
      for (int x = clamped(std::min({a.x, b.x, c.x})); x <= right; ++x) {
        const double px = x + 0.5;
        const double py = y + 0.5;
        const double u = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area;
        const double v = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area;
        const double w = 1 - u - v;
        if (u < 0 || v < 0 || w < 0) {
          continue;
        }
        Sample& sample = At(x, y);
        const double depth = u * a.z + v * b.z + w * c.z;
        if (depth > sample.depth) {
          sample = {depth, color};
        }
      }
    }
  }

  std::vector<std::uint8_t> Pixels() {
    std::vector<std::uint8_t> result;
    result.reserve(samples_.size() / (std::size_t{kFiner} * kFiner) * 4);
    for (int y = 0; y < size_; y += kFiner) {
      for (int x = 0; x < size_; x += kFiner) {
        std::array<float, 3> sum{};
        int covered = 0;
        for (int i = 0; i < kFiner * kFiner; ++i) {
          const Sample& sample = At(x + i % kFiner, y + i / kFiner);
          if (std::isfinite(sample.depth)) {
            ++covered;
            for (std::size_t channel = 0; channel < 3; ++channel) {
              sum.at(channel) += sample.color.at(channel);
            }
          }
        }
        for (const float channel : sum) {
          result.push_back(static_cast<std::uint8_t>(
              std::lround(channel / static_cast<float>(std::max(covered, 1)))));
        }
        result.push_back(static_cast<std::uint8_t>(covered * 255 / (kFiner * kFiner)));
      }
    }
    return result;
  }

 private:
  Sample& At(int x, int y) {
    return samples_[static_cast<std::size_t>(y) * static_cast<std::size_t>(size_) +
                    static_cast<std::size_t>(x)];
  }

  int size_;
  std::vector<Sample> samples_;
};

}  // namespace

std::vector<std::uint8_t> DrawPicture(std::span<const PicturedPart> parts, int size) {
  Drawing drawing(size);
  const Vec3d toward_viewer = Normalized({-1, -1, 1.5});
  const Vec3d right = Normalized(Cross({0, 0, 1}, toward_viewer));
  const Vec3d up = Cross(toward_viewer, right);
  // From the world to the directions of the picture.
  Matrix4 view;
  const std::array<Vec3d, 3> axes = {right, up * -1, toward_viewer};
  for (std::size_t row = 0; row < 3; ++row) {
    view.at(row, 0) = axes.at(row).x;
    view.at(row, 1) = axes.at(row).y;
    view.at(row, 2) = axes.at(row).z;
  }
  std::optional<Bounds> bounds;
  for (const PicturedPart& part : parts) {
    const Bounds more = part.mesh->BoundsAfter(view * part.world);
    bounds = bounds ? bounds->MergedWith(more) : more;
  }
  if (!bounds) {
    return drawing.Pixels();
  }
  constexpr double kFilled = 0.9;
  const double largest = std::max({bounds->size().x, bounds->size().y, 1e-6});
  const double scale = kFilled * drawing.size() / largest;
  const double middle = drawing.size() / 2.0;
  for (const PicturedPart& part : parts) {
    const Matrix4 matrix = view * part.world;
    std::vector<Vec3d> points;
    points.reserve(part.mesh->vertices().size());
    for (const Vec3f& vertex : part.mesh->vertices()) {
      const Vec3d point = matrix.TransformPoint(ToDouble(vertex)) - bounds->center();
      points.push_back({middle + point.x * scale, middle + point.y * scale, point.z * scale});
    }
    for (const Triangle& triangle : part.mesh->triangles()) {
      const std::array<Vec3d, 3> corners = {points[triangle[0]], points[triangle[1]],
                                            points[triangle[2]]};
      const Vec3d normal = Cross(corners[1] - corners[0], corners[2] - corners[0]);
      const double length = Length(normal);
      if (length == 0) {
        continue;
      }
      // Lit from above and from the viewer. The direction doesn't matter, since a mirrored part
      // has its corners the other way around.
      const Vec3d light = Normalized({-0.3, -0.6, 1});
      const double facing = normal.z < 0 ? -1 : 1;
      const double brightness = 0.35 + 0.65 * std::max(0.0, facing * Dot(normal, light) / length);
      const auto shade = [brightness](std::uint8_t value) {
        return static_cast<float>(value * brightness);
      };
      drawing.AddTriangle(corners,
                          {shade(part.color.red), shade(part.color.green), shade(part.color.blue)});
    }
  }
  return drawing.Pixels();
}

}  // namespace mulciber
