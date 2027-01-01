#include "core/mesh_ops/thicken/back_side.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <utility>

#include "core/geometry/box_tree.h"
#include "core/geometry/parallel.h"

namespace mulciber {

BackSide::BackSide(std::span<const Vec3d> places, std::span<const Triangle> triangles,
                   const SurfaceFinder& surroundings, std::span<const std::uint8_t> is_turned,
                   std::function<void()> check)
    : places_(places),
      triangles_(triangles),
      surroundings_(surroundings),
      is_turned_(is_turned),
      check_(std::move(check)),
      normals_(triangles.size()),
      ways_(places.size()),
      wanted_(places.size()) {
  for (std::size_t i = 0; i < triangles_.size(); ++i) {
    const Triangle& t = triangles_[i];
    const Vec3d normal = Cross(places_[t[1]] - places_[t[0]], places_[t[2]] - places_[t[0]]);
    const double length = Length(normal);
    normals_[i] = length > 0 ? normal * (1 / length) : Vec3d();
  }
}

void BackSide::Place(double thickness_mm, const std::optional<Vec3d>& way,
                     const std::function<void(double)>& report) {
  thickness_ = thickness_mm;
  is_one_way_ = way.has_value();
  if (way) {
    std::ranges::fill(ways_, *way * thickness_mm);
  } else {
    FindOwnWays();
  }
  check_();
  LimitWays();
  report(0.1);
  if (!is_one_way_) {
    Unfold(report);
    StayInRoom();
    AlignTouching();
  }
}

// The place that is behind the planes of all triangles at a corner. That keeps sharp edges sharp.
void BackSide::FindOwnWays() {
  // Of the best fit to all of these planes, weighted by the angles at the corner: the sums of the
  // products of two parts of the normals, and of the normals.
  struct Fit {
    std::array<double, 6> products = {};  // xx, yy, zz, xy, xz, yz
    Vec3d sum;
    double weight = 0;
  };
  std::vector<Fit> fits(places_.size());
  for (std::size_t i = 0; i < triangles_.size(); ++i) {
    const Triangle& t = triangles_[i];
    const Vec3d& n = normals_[i];
    if (Length(n) == 0) {
      continue;
    }
    for (std::size_t k = 0; k < 3; ++k) {
      const Vec3d a = places_[t.at((k + 1) % 3)] - places_[t.at(k)];
      const Vec3d b = places_[t.at((k + 2) % 3)] - places_[t.at(k)];
      const double angle = std::atan2(Length(Cross(a, b)), Dot(a, b));
      Fit& fit = fits[t.at(k)];
      const std::array products = {n.x * n.x, n.y * n.y, n.z * n.z,
                                   n.x * n.y, n.x * n.z, n.y * n.z};
      for (std::size_t j = 0; j < products.size(); ++j) {
        fit.products.at(j) += angle * products.at(j);
      }
      fit.sum = fit.sum + n * angle;
      fit.weight += angle;
    }
  }
  for (std::size_t i = 0; i < fits.size(); ++i) {
    const Fit& fit = fits[i];
    const double length = Length(fit.sum);
    if (!(length > 0)) {
      ways_[i] = {};
      continue;
    }
    // Planes that are nearly alike say nothing about the way along them. Then it is straight out.
    constexpr double kPull = 1e-3;
    constexpr double kLeastHeight = 0.1;
    const double height = std::max(length / fit.weight, kLeastHeight);
    const Vec3d straight = fit.sum * (1 / (length * height));
    const double one = 1 / fit.weight;
    const auto& [xx, yy, zz, xy, xz, yz] = fit.products;
    const Vec3d column_x = Vec3d{xx, xy, xz} * one + Vec3d{kPull, 0, 0};
    const Vec3d column_y = Vec3d{xy, yy, yz} * one + Vec3d{0, kPull, 0};
    const Vec3d column_z = Vec3d{xz, yz, zz} * one + Vec3d{0, 0, kPull};
    const Vec3d right = fit.sum * one + straight * kPull;
    const double whole = Dot(column_x, Cross(column_y, column_z));
    Vec3d way = {Dot(right, Cross(column_y, column_z)) / whole,
                 Dot(column_x, Cross(right, column_z)) / whole,
                 Dot(column_x, Cross(column_y, right)) / whole};
    // The point of a needle would go very far.
    constexpr double kMost = 4;
    if (const double far_way = Length(way); far_way > kMost) {
      way = way * (kMost / far_way);
    }
    ways_[i] = way * -thickness_;
  }
}

void BackSide::LimitWays() {
  ForEachInParallel(
      places_.size(),
      [this](std::size_t i) {
        // Where two surfaces face each other, both backs go beyond the middle and become one.
        // Where a back comes to the front of something, a gap remains.
        constexpr double kShare = 0.75;
        const double room = kShare * FirstAlong(surroundings_, places_[i], ways_[i], 2).distance;
        const double share = std::min(room, 1.0);
        ways_[i] = ways_[i] * share;
        wanted_[i] = thickness_ * share;
      },
      [this](double /*part*/) { check_(); });
}

void BackSide::StayInRoom() {
  ForEachInParallel(
      places_.size(),
      [this](std::size_t i) {
        constexpr double kShare = 0.9;
        const double room = kShare * FirstAlong(surroundings_, places_[i], ways_[i], 2).distance;
        ways_[i] = ways_[i] * std::min(room, 1.0);
      },
      [this](double /*part*/) { check_(); });
}

void BackSide::AlignTouching() {
  const auto key = [this](std::uint32_t i) {
    const Vec3d& p = places_[i];
    return std::array{p.x, p.y, p.z};
  };
  if (by_place_.empty()) {
    by_place_.resize(places_.size());
    std::iota(by_place_.begin(), by_place_.end(), 0U);
    std::ranges::sort(by_place_, {}, key);
  }
  for (std::size_t first = 0; first < by_place_.size();) {
    std::size_t end = first + 1;
    Vec3d sum = ways_[by_place_[first]];
    while (end < by_place_.size() && key(by_place_[end]) == key(by_place_[first])) {
      sum = sum + ways_[by_place_[end]];
      ++end;
    }
    const std::span<const std::uint32_t> group(by_place_.data() + first, end - first);
    constexpr double kAlike = 0.7;
    const bool are_alike = std::ranges::all_of(group, [&](std::uint32_t i) {
      return Dot(ways_[i], sum) >= kAlike * Length(ways_[i]) * Length(sum);
    });
    if (group.size() > 1 && are_alike) {
      for (const std::uint32_t i : group) {
        ways_[i] = sum * (1 / static_cast<double>(group.size()));
      }
    }
    first = end;
  }
}

std::size_t BackSide::FindFolds(std::vector<std::uint8_t>& is_folded) const {
  std::size_t count = 0;
  is_folded.assign(places_.size(), 0);
  for (std::size_t i = 0; i < triangles_.size(); ++i) {
    const Triangle& t = triangles_[i];
    if (Length(normals_[i]) == 0) {
      continue;
    }
    const Vec3d a = places_[t[0]] + ways_[t[0]];
    const Vec3d b = places_[t[1]] + ways_[t[1]];
    const Vec3d c = places_[t[2]] + ways_[t[2]];
    if (!(Dot(Cross(b - a, c - a), normals_[i]) > 0)) {
      ++count;
      for (const std::uint32_t corner : t) {
        is_folded[corner] = 1;
      }
    }
  }
  return count;
}

void BackSide::AddNeighbors(std::vector<std::uint8_t>& is_marked) const {
  const std::vector<std::uint8_t> before = is_marked;
  for (const Triangle& t : triangles_) {
    if (before[t[0]] + before[t[1]] + before[t[2]] > 0) {
      for (const std::uint32_t corner : t) {
        is_marked[corner] = 1;
      }
    }
  }
}

void BackSide::EvenOut(std::span<const std::uint8_t> is_moving, int passes) {
  for (int pass = 0; pass < passes; ++pass) {
    std::vector<Vec3d> sums(ways_.size());
    std::vector<double> counts(ways_.size());
    for (const Triangle& t : triangles_) {
      for (std::size_t k = 0; k < 3; ++k) {
        const std::uint32_t corner = t.at(k);
        if (is_moving[corner] != 0) {
          sums[corner] = sums[corner] + ways_[t.at((k + 1) % 3)] + ways_[t.at((k + 2) % 3)];
          counts[corner] += 2;
        }
      }
    }
    for (std::size_t i = 0; i < ways_.size(); ++i) {
      if (counts[i] > 0) {
        constexpr double kOwn = 0.4;
        ways_[i] = ways_[i] * kOwn + sums[i] * ((1 - kOwn) / counts[i]);
      }
    }
  }
}

double BackSide::MoveToDistance(std::span<const std::uint8_t> is_marked,
                                std::span<const std::uint8_t> reaches) {
  std::vector<double> lacks(ways_.size());
  ForEachInParallel(
      ways_.size(),
      [&](std::size_t i) {
        if (is_marked[i] == 0) {
          return;
        }
        const Vec3d place = places_[i] + ways_[i];
        const double limit = 2 * thickness_;
        const NearestPlace nearest = surroundings_.NearestTo(place, limit);
        if (!(nearest.distance > 0 && nearest.distance < limit)) {
          return;
        }
        const double lack = wanted_[i] - nearest.distance;
        // Too little thickness is worse than too much.
        constexpr double kTooMuch = 0.3;
        lacks[i] = std::max(lack, -kTooMuch * lack);
        const Facet& facet = surroundings_.facets()[nearest.facet];
        const Vec3d away = (place - nearest.point) * (1 / nearest.distance);
        // In front of a surface it has come out, and going farther is no help.
        const double side = Dot(away, Cross(facet[1] - facet[0], facet[2] - facet[0]));
        const bool is_behind = is_turned_[nearest.facet] != 0 ? side >= 0 : side <= 0;
        if (!reaches.empty() && is_behind) {
          constexpr double kPart = 0.7;
          ways_[i] = ways_[i] + away * (kPart * lack / (1 + reaches[i]));
        }
      },
      [this](double /*part*/) { check_(); });
  double sum = 0;
  for (const double lack : lacks) {
    sum += lack;
  }
  return sum;
}

// In a hollow that is narrower than twice the thickness, and on anything rough, corners go past
// each other. Where that happens, each takes the average of the ways around it, and then goes back
// to the right distance. So they meet where the new side has an edge. Around folds that stay, more
// and more corners give way, and no longer go back all the way. What still folds over after that
// has to be cut away.
void BackSide::Unfold(const std::function<void(double)>& report) {
  constexpr int kMostRounds = 150;
  constexpr int kPatience = 20;
  constexpr int kUsualRounds = 40;
  std::vector<std::uint8_t> is_marked(places_.size());
  std::vector<std::uint8_t> is_folded;
  std::vector<std::uint8_t> ages(places_.size());  // In how many rounds there was a fold.
  std::vector<std::uint8_t> reaches(places_.size());
  std::vector<Vec3d> best;
  double least = std::numeric_limits<double>::infinity();
  int improved_at = 0;
  // More rounds are of no use when they no longer make it better.
  for (int round = 0; round < kMostRounds && round - improved_at < kPatience; ++round) {
    check_();
    report(0.1 + 0.9 * std::min(1.0, static_cast<double>(round) / kUsualRounds));
    const std::size_t count = FindFolds(is_folded);
    if (round == 0 && count == 0) {
      return;
    }
    // A fold is worse than too little thickness, which it may end in.
    constexpr double kFold = 2;
    const double lack = MoveToDistance(is_marked, {}) / thickness_;
    const double cost = round == 0 ? least : lack + kFold * static_cast<double>(count);
    if (cost < least) {
      constexpr double kClearly = 0.97;
      improved_at = cost < kClearly * least ? round : improved_at;
      least = cost;
      best = ways_;
    }
    for (std::size_t i = 0; i < ages.size(); ++i) {
      constexpr int kYoung = 8;
      constexpr int kSlowness = 1;
      constexpr std::uint8_t kOldest = 100;
      ages[i] = static_cast<std::uint8_t>(std::min(ages[i] + is_folded[i], int{kOldest}));
      if (ages[i] > kYoung) {
        reaches[i] =
            std::max(reaches[i], static_cast<std::uint8_t>(1 + (ages[i] - kYoung) / kSlowness));
      }
    }
    Spread(reaches);
    AddNeighbors(is_folded);
    for (std::size_t i = 0; i < is_marked.size(); ++i) {
      if (reaches[i] > 0) {
        is_folded[i] = 1;
      }
      is_marked[i] |= is_folded[i];
    }
    constexpr int kPasses = 3;
    EvenOut(is_folded, kPasses);
    MoveToDistance(is_marked, reaches);
  }
  ways_ = std::move(best);
}

void BackSide::Spread(std::vector<std::uint8_t>& reaches) const {
  const std::vector<std::uint8_t> before = reaches;
  for (const Triangle& t : triangles_) {
    const int most = std::max({before[t[0]], before[t[1]], before[t[2]]});
    for (const std::uint32_t corner : t) {
      reaches[corner] = static_cast<std::uint8_t>(std::max<int>(reaches[corner], most - 1));
    }
  }
}

void BackSide::DrawBack(std::span<const std::uint8_t> is_moving, double share) {
  std::vector<std::uint8_t> is_near(is_moving.begin(), is_moving.end());
  AddNeighbors(is_near);
  constexpr int kPasses = 3;
  EvenOut(is_near, kPasses);
  for (std::size_t i = 0; i < ways_.size(); ++i) {
    if (is_moving[i] != 0) {
      ways_[i] = ways_[i] * share;
    }
  }
  if (!is_one_way_) {
    AlignTouching();
  }
}

Meeting FirstAlong(const SurfaceFinder& finder, const Vec3d& from, const Vec3d& way, double reach) {
  Meeting nearest{.distance = reach, .facet = {}};
  Box box;
  box.Add(ToFloat(from));
  box.Add(ToFloat(from + way * reach));
  finder.tree().ForEachMeeting(box, [&](std::uint32_t number) {
    const Facet& facet = finder.facets()[number];
    if (facet[0] == from || facet[1] == from || facet[2] == from) {
      return;
    }
    const Vec3d along = facet[1] - facet[0];
    const Vec3d across = facet[2] - facet[0];
    const Vec3d p = Cross(way, across);
    const double whole = Dot(along, p);
    if (whole == 0) {
      return;
    }
    constexpr double kEdge = 1e-9;
    const Vec3d start = from - facet[0];
    const double u = Dot(start, p) / whole;
    const Vec3d q = Cross(start, along);
    const double v = Dot(way, q) / whole;
    if (u < -kEdge || v < -kEdge || u + v > 1 + kEdge) {
      return;
    }
    const double distance = Dot(across, q) / whole;
    if (distance > kEdge && distance < nearest.distance) {
      nearest = {distance, number};
    }
  });
  return nearest;
}

}  // namespace mulciber
