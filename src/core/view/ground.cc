#include "core/view/ground.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

namespace mulciber {
namespace {

// How far the ground goes, compared to the distance of the camera.
constexpr double kReach = 30;

double ReachOf(const Camera& camera, double distance_to_plane) {
  return kReach * std::max({camera.distance_mm, std::abs(distance_to_plane), 1e-3});
}

// From the unit square to a square with this middle and half size.
Matrix4 Place(const Vec3d& middle, const Vec3d& along, const Vec3d& across, double reach) {
  const Vec3d corner = middle - along * reach - across * reach;
  const Vec3d normal = Cross(along, across);
  Matrix4 result;
  std::size_t column = 0;
  for (const Vec3d& side : {along * (2 * reach), across * (2 * reach), normal, corner}) {
    result.at(0, column) = side.x;
    result.at(1, column) = side.y;
    result.at(2, column) = side.z;
    ++column;
  }
  return result;
}

// What is left after taking away a multiple of a large step.
double WithoutLargeSteps(double value, double reach, double step) {
  const double large = step * std::pow(10, std::ceil(std::log10(2 * reach / step)));
  return std::remainder(value, large);
}

// How many millimeters one point of the view is at the target.
double PointSize(const Camera& camera, const ViewSize& size) {
  const double half = camera.vertical_field_degrees * std::numbers::pi / 360;
  return 2 * camera.distance_mm * std::tan(half) / std::max(size.height, 1.0);
}

struct Interval {
  double from = 0;
  double to = 0;
};

class Labeler {
 public:
  Labeler(const Camera& camera, const ViewSize& size, const Matrix4& frame, double smallest_mm,
          const std::function<ViewSize(const AxisLabel&)>& size_of,
          const std::vector<ViewArea>& covered)
      : camera_(camera),
        view_(camera.ViewMatrix()),
        size_(size),
        frame_(frame),
        origin_(frame.TransformPoint({})),
        smallest_(smallest_mm),
        size_of_(size_of),
        boxes_(covered) {}

  void AddLetter(Axis axis) {
    const auto seen = SeenPart(axis);
    if (!seen || seen->to <= 0) {
      return;
    }
    // Back from the end until there is room.
    constexpr int kTries = 25;
    const double start = std::max(seen->from, 0.0);
    for (int i = 0; i < kTries; ++i) {
      AxisLabel label{.axis = axis, .is_letter = true};
      label.distance_mm = seen->to - (seen->to - start) * i / kTries;
      if (const auto box = Fit(label, {})) {
        Take(label, *box);
        return;
      }
    }
  }

  void AddDistances(Axis axis, double step) {
    const auto seen = SeenPart(axis);
    if (!seen) {
      return;
    }
    const double length = seen->to - seen->from;
    const double large = step * std::pow(10, std::ceil(std::log10(length / step)));
    const auto first = static_cast<std::int64_t>(std::floor(seen->from / large));
    const auto last = static_cast<std::int64_t>(std::ceil(seen->to / large));
    for (std::int64_t i = first; i <= last; ++i) {
      AxisLabel label{.axis = axis, .distance_mm = static_cast<double>(i) * large};
      // The one at the origin is for all axes.
      if (i == 0 && axis != Axis::kX) {
        continue;
      }
      if (const auto box = Fit(label, {}); box && IsIn(label.distance_mm, *seen)) {
        Take(label, *box);
      }
    }
    for (std::int64_t i = first; i < last; ++i) {
      Divide(axis, *seen, static_cast<double>(i) * large, large, 2);
    }
  }

  std::vector<AxisLabel> Finish() { return std::move(labels_); }

 private:
  static bool IsIn(double value, const Interval& interval) {
    return value >= interval.from && value <= interval.to;
  }

  Vec3d AlongAxis(Axis axis) const { return frame_.TransformVector(Direction(axis)); }

  // The part of an axis that can be seen, as distances from the origin.
  std::optional<Interval> SeenPart(Axis axis) const {
    const Vec3d start = view_.TransformPoint(origin_);
    const Vec3d change = view_.TransformVector(AlongAxis(axis));
    const double middle = Dot(camera_.target - origin_, AlongAxis(axis));
    // Where the ground hasn't faded much yet.
    const double reach = 0.4 * kReach * camera_.distance_mm;
    Interval result{middle - reach, middle + reach};
    const double half = std::tan(camera_.vertical_field_degrees * std::numbers::pi / 360);
    const double aspect = size_.width / size_.height;
    const bool is_flat = camera_.projection == Projection::kOrthographic;
    // Each of these is a + b * t >= 0 for a point at the distance t.
    const double depth_a = is_flat ? camera_.distance_mm : -start.z;
    const double depth_b = is_flat ? 0 : -change.z;
    const auto keep = [&result](double a, double b) {
      if (b > 0) {
        result.from = std::max(result.from, -a / b);
      } else if (b < 0) {
        result.to = std::min(result.to, -a / b);
      } else if (a < 0) {
        result.to = result.from - 1;
      }
    };
    keep(depth_a - camera_.distance_mm / 100, depth_b);
    for (const double side : {-1.0, 1.0}) {
      keep(depth_a * half * aspect + side * start.x, depth_b * half * aspect + side * change.x);
      keep(depth_a * half + side * start.y, depth_b * half + side * change.y);
    }
    return result.to > result.from ? std::optional(result) : std::nullopt;
  }

  // In points.
  std::optional<ViewPoint> SpotOf(double distance_mm, const Vec3d& along) const {
    const auto seen = camera_.Seen(view_.TransformPoint(origin_ + along * distance_mm),
                                   size_.width / size_.height);
    return seen ? std::optional(ViewPoint{seen->x * size_.width, seen->y * size_.height})
                : std::nullopt;
  }

  // Where a label is, or nothing if it would be cut off or on another one.
  std::optional<ViewArea> Fit(AxisLabel& label, const std::vector<ViewArea>& others) const {
    const Vec3d along = AlongAxis(label.axis);
    const auto spot = SpotOf(label.distance_mm, along);
    // Which way the axis goes there.
    const auto next = SpotOf(label.distance_mm + camera_.distance_mm * 1e-3, along);
    if (!spot || !next) {
      return std::nullopt;
    }
    // Beside the axis, below it or on its right.
    double side_x = -(next->y - spot->y);
    double side_y = next->x - spot->x;
    const double length = std::hypot(side_x, side_y);
    if (!(length > 0)) {
      return std::nullopt;
    }
    const double sign = side_y / length < -0.1 || (side_y / length < 0.1 && side_x < 0) ? -1 : 1;
    side_x *= sign / length;
    side_y *= sign / length;
    constexpr double kFromLine = 5;
    constexpr double kGap = 8;
    const ViewSize text = size_of_(label);
    const double distance =
        kFromLine + std::abs(side_x) * text.width / 2 + std::abs(side_y) * text.height / 2;
    label.x = spot->x + side_x * distance - text.width / 2;
    label.y = spot->y + side_y * distance - text.height / 2;
    const ViewArea box{label.x, label.y, label.x + text.width, label.y + text.height};
    if (!(box.left >= 0 && box.top >= 0 && box.right <= size_.width &&
          box.bottom <= size_.height)) {
      return std::nullopt;
    }
    const auto touches = [&box](const ViewArea& other) {
      return box.left < other.right + kGap && other.left < box.right + kGap &&
             box.top < other.bottom + kGap && other.top < box.bottom + kGap;
    };
    if (std::ranges::any_of(boxes_, touches) || std::ranges::any_of(others, touches)) {
      return std::nullopt;
    }
    return box;
  }

  void Take(const AxisLabel& label, const ViewArea& box) {
    labels_.push_back(label);
    boxes_.push_back(box);
  }

  // Adds the distances between two others if there is room for all of them, and then the ones
  // between those. By turns 1 and 4, so that all are multiples of 5 or 1 with some zeros.
  void Divide(Axis axis, const Interval& seen, double from, double length, int count) {
    const double step = length / count;
    if (step < smallest_ * (1 - 1e-9) || from > seen.to || from + length < seen.from) {
      return;
    }
    std::vector<AxisLabel> added;
    std::vector<ViewArea> added_boxes;
    for (int i = 1; i < count; ++i) {
      AxisLabel label{.axis = axis, .distance_mm = from + i * step};
      if (!IsIn(label.distance_mm, seen)) {
        continue;
      }
      const auto box = Fit(label, added_boxes);
      if (!box && IsCutOff(label)) {
        continue;
      }
      if (!box) {
        return;
      }
      added.push_back(label);
      added_boxes.push_back(*box);
    }
    for (std::size_t i = 0; i < added.size(); ++i) {
      Take(added[i], added_boxes[i]);
    }
    constexpr std::size_t kMost = 200;
    for (int i = 0; i < count && labels_.size() < kMost; ++i) {
      Divide(axis, seen, from + i * step, step, count == 2 ? 5 : 2);
    }
  }

  // Whether its text goes over the edge of the view.
  bool IsCutOff(const AxisLabel& label) const {
    const ViewSize text = size_of_(label);
    return !(label.x >= 0 && label.y >= 0 && label.x + text.width <= size_.width &&
             label.y + text.height <= size_.height);
  }

  const Camera& camera_;
  Matrix4 view_;
  ViewSize size_;
  Matrix4 frame_;
  Vec3d origin_;
  double smallest_;
  const std::function<ViewSize(const AxisLabel&)>& size_of_;
  std::vector<AxisLabel> labels_;
  std::vector<ViewArea> boxes_;
};

}  // namespace

GroundPatch PatchOfGrid(const Camera& camera, const Matrix4& frame, Axis normal, double step_mm) {
  const Vec3d origin = frame.TransformPoint({});
  const auto axis = [&frame](Axis which) { return frame.TransformVector(Direction(which)); };
  const Vec3d along = normal == Axis::kX ? axis(Axis::kY) : axis(Axis::kX);
  const Vec3d across = normal == Axis::kZ ? axis(Axis::kY) : axis(Axis::kZ);
  const Vec3d out = axis(normal);
  const double reach = ReachOf(camera, Dot(camera.Position() - origin, out));
  const Vec3d from_origin = camera.target - origin;
  const Vec3d middle = camera.target - out * Dot(from_origin, out);
  return {.place = Place(middle, along, across, reach),
          .size_mm = 2 * reach,
          .grid_x_mm = WithoutLargeSteps(Dot(from_origin, along), reach, step_mm),
          .grid_y_mm = WithoutLargeSteps(Dot(from_origin, across), reach, step_mm)};
}

GroundPatch PatchOfAxis(const Camera& camera, const Matrix4& frame, Axis axis) {
  const Vec3d origin = frame.TransformPoint({});
  const Vec3d along = frame.TransformVector(Direction(axis));
  // Flat on the ground, or for the upright axis, toward the camera.
  Vec3d across = frame.TransformVector(Direction(axis == Axis::kX ? Axis::kY : Axis::kX));
  if (axis == Axis::kZ) {
    const Vec3d back = camera.ViewMatrix().Inverse().value_or(Matrix4()).TransformVector({0, 0, 1});
    const Vec3d beside = Cross(along, back);
    constexpr double kFromItsEnd = 1e-6;
    if (Length(beside) > kFromItsEnd) {
      across = Normalized(beside);
    }
  }
  const Vec3d middle = origin + along * Dot(camera.target - origin, along);
  const double reach = ReachOf(camera, Length(camera.Position() - middle));
  return {.place = Place(middle, along, across, reach), .size_mm = 2 * reach};
}

double VisibleStep(const Camera& camera, const ViewSize& size, double unit_mm) {
  constexpr double kLeastPoints = 12;
  constexpr double kLeastSteps = 1e-3;
  const double steps = PointSize(camera, size) * kLeastPoints / unit_mm;
  return unit_mm * std::max(std::pow(10, std::ceil(std::log10(steps))), kLeastSteps);
}

std::vector<AxisLabel> LabelsOfAxes(const Camera& camera, const ViewSize& size,
                                    const Matrix4& frame, double step_mm, double smallest_mm,
                                    const std::function<ViewSize(const AxisLabel&)>& size_of,
                                    const std::vector<ViewArea>& covered) {
  Labeler labeler(camera, size, frame, smallest_mm, size_of, covered);
  for (const Axis axis : {Axis::kX, Axis::kY, Axis::kZ}) {
    labeler.AddLetter(axis);
  }
  for (const Axis axis : {Axis::kX, Axis::kY, Axis::kZ}) {
    labeler.AddDistances(axis, step_mm);
  }
  return labeler.Finish();
}

}  // namespace mulciber
