#include "core/geometry/screw_thread.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <utility>
#include <variant>
#include <vector>

namespace mulciber {
namespace {

constexpr double kInch = 25.4;
constexpr double kTurn = 2 * std::numbers::pi;

constexpr ThreadSize Inch(std::string_view name, double inches, double turns_per_inch) {
  return {.name = name, .width = inches * kInch, .pitch = kInch / turns_per_inch};
}

constexpr std::array kSizes = {
    ThreadSize{"M3", 3, 0.5},    ThreadSize{"M4", 4, 0.7},   ThreadSize{"M5", 5, 0.8},
    ThreadSize{"M6", 6, 1},      ThreadSize{"M8", 8, 1.25},  ThreadSize{"M10", 10, 1.5},
    ThreadSize{"M12", 12, 1.75}, ThreadSize{"M16", 16, 2},   ThreadSize{"M20", 20, 2.5},
    ThreadSize{"M24", 24, 3},    ThreadSize{"M30", 30, 3.5}, ThreadSize{"M36", 36, 4},
    Inch("#4-40", 0.112, 40),    Inch("#6-32", 0.138, 32),   Inch("#8-32", 0.164, 32),
    Inch("#10-24", 0.19, 24),    Inch("1/4-20", 0.25, 20),   Inch("5/16-18", 0.3125, 18),
    Inch("3/8-16", 0.375, 16),   Inch("1/2-13", 0.5, 13),    Inch("5/8-11", 0.625, 11),
    Inch("3/4-10", 0.75, 10),    Inch("1-8", 1, 8),
};

// From the outside to the bottom of a groove, for a pitch of 1: 5/8 of the height of a triangle
// with equal sides.
constexpr double kGroove = 0.625 * 0.866025403784;

// How far what is taken away goes beyond an open end.
constexpr double kBeyondMm = 0.5;

// The surface at one angle, from the bottom to the top.
struct Point {
  double z = 0;
  double radius = 0;
};
using Column = std::vector<Point>;

double RadiusAt(const Point& a, const Point& b, double z) {
  return b.z > a.z ? a.radius + (b.radius - a.radius) * (z - a.z) / (b.z - a.z) : a.radius;
}

class ThreadMaker {
 public:
  explicit ThreadMaker(const ScrewThread& thread) : thread_(thread) {
    const bool is_hole = thread.kind == ThreadKind::kHole;
    const double change = is_hole ? thread.allowance / 2 : -thread.allowance / 2;
    outer_ = thread.width / 2 + change;
    inner_ = outer_ - kGroove * thread.pitch;
    const bool is_taken_away = thread.kind != ThreadKind::kRod;
    bottom_ = thread.bottom - (is_taken_away && thread.is_open_at_bottom ? kBeyondMm : 0);
    top_ = thread.top + (is_taken_away && thread.is_open_at_top ? kBeyondMm : 0);
    constexpr double kOffMm = 0.01;
    constexpr double kFewest = 32;
    constexpr double kMost = 120;
    sides_ = static_cast<std::size_t>(
        std::clamp(std::ceil(std::numbers::pi / std::acos(1 - std::min(kOffMm / outer_, 0.5))),
                   kFewest, kMost));
    // So that the flat sides of a hole are outside of the circle.
    stretch_ = is_hole ? 1 / std::cos(std::numbers::pi / static_cast<double>(sides_)) : 1;
  }

  MeshPtr Make() {
    std::vector<std::vector<std::uint32_t>> columns;
    for (std::size_t side = 0; side < sides_; ++side) {
      const double part = static_cast<double>(side) / static_cast<double>(sides_);
      points_.push_back(ColumnAt(part));
      std::vector<std::uint32_t>& numbers = columns.emplace_back();
      for (const Point& point : points_.back()) {
        numbers.push_back(Add(side, point.radius * stretch_, point.z));
      }
    }
    for (std::size_t side = 0; side < sides_; ++side) {
      Join(side, columns[side], columns[(side + 1) % sides_]);
    }
    Close(columns);
    auto made = Mesh::Create(std::move(vertices_), std::move(triangles_));
    return std::holds_alternative<MeshPtr>(made) ? std::get<MeshPtr>(std::move(made)) : nullptr;
  }

 private:
  // For a part of a turn.
  Column ColumnAt(double part) const {
    struct Corner {
      double at = 0;  // In turns, from the middle of an outer edge.
      bool is_outer = false;
    };
    constexpr std::array kProfile = {Corner{-1.0 / 16, true}, Corner{1.0 / 16, true},
                                     Corner{3.0 / 8, false}, Corner{5.0 / 8, false}};
    const double pitch = thread_.pitch;
    Column whole;
    for (double turn = std::floor(bottom_ / pitch - part) - 1; (turn + part - 1) * pitch < top_;
         ++turn) {
      for (const Corner& corner : kProfile) {
        whole.push_back({(turn + part + corner.at) * pitch, corner.is_outer ? outer_ : inner_});
      }
    }
    return Simplified(Beveled(Cut(whole)));
  }

  // Between both ends, and with corners where the bevels begin.
  Column Cut(const Column& whole) const {
    std::vector<double> levels = {bottom_, top_};
    for (const double level : {thread_.bottom, thread_.bottom + outer_ - inner_, thread_.top,
                               thread_.top - outer_ + inner_}) {
      if (level > bottom_ && level < top_) {
        levels.push_back(level);
      }
    }
    std::ranges::sort(levels);
    Column result;
    auto level = levels.begin();
    for (std::size_t i = 1; i < whole.size(); ++i) {
      for (; level != levels.end() && *level <= whole[i].z; ++level) {
        result.push_back({*level, RadiusAt(whole[i - 1], whole[i], *level)});
      }
      if (whole[i].z > bottom_ && whole[i].z < top_) {
        result.push_back(whole[i]);
      }
    }
    return result;
  }

  // A hole is at least this wide at a height, and the others at most.
  double Limit(double z) const {
    const bool is_hole = thread_.kind == ThreadKind::kHole;
    const double deep = outer_ - inner_;
    double in = deep;  // From the nearest open end.
    if (thread_.is_open_at_bottom) {
      in = std::min(in, z - thread_.bottom);
    }
    if (thread_.is_open_at_top) {
      in = std::min(in, thread_.top - z);
    }
    in = std::max(in, 0.0);
    return is_hole ? outer_ - in : inner_ + in;
  }

  Column Beveled(const Column& column) const {
    const bool is_hole = thread_.kind == ThreadKind::kHole;
    const auto over = [&](const Point& point) {
      const double over_limit = point.radius - Limit(point.z);
      return is_hole ? -over_limit : over_limit;
    };
    Column result;
    for (std::size_t i = 0; i < column.size(); ++i) {
      if (i > 0) {
        const double before = over(column[i - 1]);
        const double now = over(column[i]);
        if (before * now < 0) {
          const double z =
              column[i - 1].z + (column[i].z - column[i - 1].z) * before / (before - now);
          result.push_back({z, RadiusAt(column[i - 1], column[i], z)});
        }
      }
      result.push_back(over(column[i]) > 0 ? Point{column[i].z, Limit(column[i].z)} : column[i]);
    }
    return result;
  }

  // Without corners that are too near to each other. Both ends stay.
  Column Simplified(const Column& column) const {
    const double least = 1e-3 * thread_.pitch;
    Column result = {column.front()};
    for (std::size_t i = 1; i + 1 < column.size(); ++i) {
      if (column[i].z - result.back().z > least && column.back().z - column[i].z > least) {
        result.push_back(column[i]);
      }
    }
    result.push_back(column.back());
    return result;
  }

  std::uint32_t Add(std::size_t side, double radius, double z) {
    const double angle = kTurn * static_cast<double>(side) / static_cast<double>(sides_) *
                         (thread_.is_left_handed ? -1 : 1);
    vertices_.push_back({static_cast<float>(radius * std::cos(angle)),
                         static_cast<float>(radius * std::sin(angle)), static_cast<float>(z)});
    return static_cast<std::uint32_t>(vertices_.size() - 1);
  }

  // Its front is where the corners go counterclockwise for a rod or a hole with a right-hand
  // thread.
  void AddTriangle(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    if ((thread_.kind == ThreadKind::kRing) != thread_.is_left_handed) {
      std::swap(b, c);
    }
    triangles_.push_back({a, b, c});
  }

  void Join(std::size_t side, const std::vector<std::uint32_t>& here,
            const std::vector<std::uint32_t>& next) {
    const Column& a = points_[side];
    const Column& b = points_[(side + 1) % sides_];
    // Edges go along the thread.
    const double rise = thread_.pitch / static_cast<double>(sides_);
    std::size_t i = 0;
    std::size_t k = 0;
    while (i + 1 < a.size() || k + 1 < b.size()) {
      const bool can_i = i + 1 < a.size();
      const bool can_k = k + 1 < b.size();
      if (can_i && (!can_k || a[i + 1].z + rise < b[k + 1].z + 1e-9)) {
        AddTriangle(here[i], next[k], here[i + 1]);
        ++i;
      } else {
        AddTriangle(here[i], next[k], next[k + 1]);
        ++k;
      }
    }
  }

  void Close(const std::vector<std::vector<std::uint32_t>>& columns) {
    if (thread_.kind != ThreadKind::kRing) {
      const std::uint32_t low = Add(0, 0, bottom_);
      const std::uint32_t high = Add(0, 0, top_);
      for (std::size_t side = 0; side < sides_; ++side) {
        const std::vector<std::uint32_t>& next = columns[(side + 1) % sides_];
        AddTriangle(low, next.front(), columns[side].front());
        AddTriangle(high, columns[side].back(), next.back());
      }
      return;
    }
    const double radius =
        thread_.ring_width / 2 / std::cos(std::numbers::pi / static_cast<double>(sides_));
    std::vector<std::array<std::uint32_t, 2>> walls;
    for (std::size_t side = 0; side < sides_; ++side) {
      walls.push_back({Add(side, radius, bottom_), Add(side, radius, top_)});
    }
    for (std::size_t side = 0; side < sides_; ++side) {
      const auto& here = walls[side];
      const auto& next = walls[(side + 1) % sides_];
      const std::vector<std::uint32_t>& inside = columns[side];
      const std::vector<std::uint32_t>& next_inside = columns[(side + 1) % sides_];
      // Turned over by AddTriangle(), since the thread is on its inside.
      AddTriangle(here[0], here[1], next[1]);
      AddTriangle(here[0], next[1], next[0]);
      AddTriangle(inside.front(), here[0], next[0]);
      AddTriangle(inside.front(), next[0], next_inside.front());
      AddTriangle(inside.back(), next_inside.back(), next[1]);
      AddTriangle(inside.back(), next[1], here[1]);
    }
  }

  ScrewThread thread_;
  double outer_ = 0;
  double inner_ = 0;
  double bottom_ = 0;
  double top_ = 0;
  double stretch_ = 1;
  std::size_t sides_ = 0;
  std::vector<Column> points_;
  std::vector<Vec3f> vertices_;
  std::vector<Triangle> triangles_;
};

}  // namespace

std::span<const ThreadSize> ThreadSizes() { return kSizes; }

double CoreWidth(double width, double pitch) { return width - 2 * kGroove * pitch; }

std::size_t NearestThreadSize(double width, bool is_hole) {
  std::size_t result = 0;
  double nearest = std::numeric_limits<double>::infinity();
  for (std::size_t i = 0; i < kSizes.size(); ++i) {
    const ThreadSize& size = kSizes.at(i);
    const double off = std::abs((is_hole ? CoreWidth(size.width, size.pitch) : size.width) - width);
    if (off < nearest) {
      nearest = off;
      result = i;
    }
  }
  return result;
}

ScrewThread Corrected(ScrewThread thread) {
  constexpr double kThinnest = 1;
  constexpr double kWidest = 1000;
  constexpr double kFinest = 0.2;
  constexpr double kMostAllowance = 2;
  constexpr double kFarthest = 10000;
  thread.width = std::clamp(thread.width, kThinnest, kWidest);
  // Half of the radius is left.
  thread.pitch = std::clamp(thread.pitch, kFinest, std::max(kFinest, thread.width / 4 / kGroove));
  thread.allowance = std::clamp(thread.allowance, 0.0, std::min(kMostAllowance, thread.width / 4));
  thread.bottom = std::clamp(thread.bottom, -kFarthest, kFarthest);
  thread.top = std::clamp(thread.top, thread.bottom + 0.1, kFarthest + 1);
  // It must be outside of the thread.
  thread.ring_width = std::clamp(thread.ring_width, thread.width + 0.1, 2 * kWidest);
  return thread;
}

MeshPtr MakeScrewThread(const ScrewThread& thread) {
  if ((thread.top - thread.bottom) / thread.pitch > kMostThreadTurns) {
    return nullptr;
  }
  return ThreadMaker(thread).Make();
}

}  // namespace mulciber
