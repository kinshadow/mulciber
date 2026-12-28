#include "core/geometry/bridge.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"

namespace mulciber {
namespace {

using Outline = std::vector<Vec3d>;

// Counterclockwise from above.
Outline Circle(int count, double radius, double z) {
  Outline outline;
  for (int i = 0; i < count; ++i) {
    const double angle = 2 * std::numbers::pi * i / count;
    outline.push_back({radius * std::cos(angle), radius * std::sin(angle), z});
  }
  return outline;
}

Outline Square(double half, double z) {
  return {{-half, -half, z}, {half, -half, z}, {half, half, z}, {-half, half, z}};
}

Outline Star(int points, double z) {
  Outline outline = Circle(2 * points, 10, z);
  for (std::size_t i = 1; i < outline.size(); i += 2) {
    outline[i] = {outline[i].x / 2, outline[i].y / 2, z};
  }
  return outline;
}

double AreaOf(const std::vector<Triangle>& triangles, const Outline& first, const Outline& second) {
  Outline all = first;
  all.insert(all.end(), second.begin(), second.end());
  double area = 0;
  for (const Triangle& triangle : triangles) {
    const Vec3d& corner = all.at(triangle[0]);
    area += Length(Cross(all.at(triangle[1]) - corner, all.at(triangle[2]) - corner)) / 2;
  }
  return area;
}

// Two pointed cups with their openings toward each other, and the band between them. `upper` is
// counterclockwise from above, like `lower`.
MeshPtr JoinedCups(const Outline& lower, const Outline& upper) {
  // Seen from outside, the triangles of a wall go along its upper edge from right to left.
  const Outline reversed(lower.rbegin(), lower.rend());
  const std::optional<std::vector<Triangle>> band = BridgeOutlines(reversed, upper);
  if (!band) {
    return nullptr;
  }
  std::vector<Vec3f> vertices;
  for (const Outline& outline : {reversed, upper}) {
    std::ranges::transform(outline, std::back_inserter(vertices), ToFloat);
  }
  std::vector<Triangle> triangles = *band;
  const auto add_cone = [&](std::size_t begin, std::size_t count, const Vec3f& tip) {
    const auto tip_index = static_cast<std::uint32_t>(vertices.size());
    vertices.push_back(tip);
    for (std::size_t i = 0; i < count; ++i) {
      triangles.push_back({static_cast<std::uint32_t>(begin + i),
                           static_cast<std::uint32_t>(begin + (i + 1) % count), tip_index});
    }
  };
  add_cone(0, lower.size(), {0, 0, -30});
  add_cone(lower.size(), upper.size(), {0, 0, 40});
  const Mesh::CreateResult mesh = Mesh::Create(std::move(vertices), std::move(triangles));
  return std::get<MeshPtr>(mesh);
}

void ExpectClean(const Outline& lower, const Outline& upper) {
  const MeshPtr mesh = JoinedCups(lower, upper);
  ASSERT_TRUE(mesh);
  EXPECT_TRUE(CheckMesh(*mesh).is_solid());
  const std::optional<Crossings> crossings = FindCrossings(*mesh);
  ASSERT_TRUE(crossings);
  EXPECT_TRUE(crossings->lines.empty());
}

TEST(BridgeTest, EqualOutlinesGiveStraightWalls) {
  const Outline lower = Square(5, 0);
  const Outline upper = Square(5, 2);
  const Outline reversed(upper.rbegin(), upper.rend());
  const std::optional<std::vector<Triangle>> band = BridgeOutlines(lower, reversed);
  ASSERT_TRUE(band);
  EXPECT_EQ(band->size(), 8U);
  EXPECT_NEAR(AreaOf(*band, lower, reversed), 4 * 10 * 2, 1e-9);
}

TEST(BridgeTest, JoinsDifferentShapesAndNumbersOfCorners) {
  ExpectClean(Circle(64, 10, 0), Circle(12, 10, 1));
  ExpectClean(Circle(64, 6, 0), Square(8, 3));
  ExpectClean(Square(8, 0), Circle(200, 5, 0.05));
  ExpectClean(Star(5, 0), Circle(40, 9, 2));
  ExpectClean(Star(5, 0), Star(8, 1));
}

TEST(BridgeTest, JoinsJaggedOutlinesOnWavySurfaces) {
  std::mt19937 random(3);  // NOLINT(cert-msc51-cpp): the same shapes every time
  const auto between = [&](double low, double high) {
    return low +
           (high - low) * static_cast<double>(random()) / static_cast<double>(std::mt19937::max());
  };
  for (int i = 0; i < 40; ++i) {
    SCOPED_TRACE(i);
    const auto make = [&](double z) {
      Outline outline = Circle(5 + static_cast<int>(between(0, 60)), 1, z);
      for (Vec3d& corner : outline) {
        const double radius = between(5, 15);
        // Two waves around the opening.
        corner = {corner.x * radius, corner.y * radius, z + 0.8 * corner.x * corner.y};
      }
      return outline;
    };
    const Outline lower = make(0);
    ExpectClean(lower, make(1));
  }
}

// The best of all bands that begin at corner 0 of the first outline, tried one by one.
double SmallestArea(const Outline& first, const Outline& second) {
  const std::size_t rows = first.size();
  const std::size_t columns = second.size();
  const auto area = [](const Vec3d& a, const Vec3d& b, const Vec3d& c) {
    return Length(Cross(b - a, c - a)) / 2;
  };
  double best = std::numeric_limits<double>::infinity();
  for (std::size_t start = 0; start < columns; ++start) {
    const auto at = [&](std::size_t column) {
      return second[(2 * columns - 1 - start - column % columns) % columns];
    };
    std::vector<std::vector<double>> costs(rows + 1, std::vector<double>(columns + 1, 0));
    for (std::size_t i = 0; i <= rows; ++i) {
      for (std::size_t j = 0; j <= columns; ++j) {
        double cost = i + j == 0 ? 0 : std::numeric_limits<double>::infinity();
        if (i > 0) {
          cost = std::min(cost, costs[i - 1][j] + area(first[i - 1], first[i % rows], at(j)));
        }
        if (j > 0) {
          cost = std::min(cost, costs[i][j - 1] + area(at(j - 1), at(j), first[i % rows]));
        }
        costs[i][j] = cost;
      }
    }
    best = std::min(best, costs[rows][columns]);
  }
  return best;
}

TEST(BridgeTest, FindsTheSmallestBand) {
  std::mt19937 random(5);  // NOLINT(cert-msc51-cpp): the same shapes every time
  for (int i = 0; i < 100; ++i) {
    SCOPED_TRACE(i);
    const auto make = [&](double z) {
      Outline outline = Circle(3 + static_cast<int>(random() % 20), 1, z);
      for (Vec3d& corner : outline) {
        const double radius = 5 + static_cast<double>(random() % 1000) / 100;
        corner = {corner.x * radius, corner.y * radius, z};
      }
      return outline;
    };
    const Outline first = make(0);
    Outline second = make(3);
    std::ranges::reverse(second);
    const std::optional<std::vector<Triangle>> band = BridgeOutlines(first, second);
    ASSERT_TRUE(band);
    EXPECT_EQ(band->size(), first.size() + second.size());
    EXPECT_NEAR(AreaOf(*band, first, second), SmallestArea(first, second), 1e-6);
  }
}

TEST(BridgeTest, LongOutlinesAreBridgedToo) { ExpectClean(Circle(700, 10, 0), Circle(500, 9, 1)); }

TEST(BridgeTest, RefusesWhatIsNoOpeningOrTooLong) {
  const Outline line = {{0, 0, 0}, {1, 0, 0}};
  EXPECT_FALSE(BridgeOutlines(line, Square(1, 0)));
  EXPECT_FALSE(BridgeOutlines(Square(1, 0), line));
  const Outline many(10'000);
  EXPECT_FALSE(BridgeOutlines(many, many));
}

}  // namespace
}  // namespace mulciber
