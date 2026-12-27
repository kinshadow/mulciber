#include "core/document/paint_tree.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace mulciber {
namespace {

// Places are shares of the second and the third corner.
constexpr std::array<Vec3f, 3> kWhole = {{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}};
constexpr double kSize = 10;

std::vector<PaintPiece> Read(const std::string& text) {
  std::vector<PaintPiece> pieces;
  EXPECT_TRUE(ReadPaint(text, kWhole, pieces)) << text;
  return pieces;
}

double Side(const Vec3d& a, const Vec3d& b, const Vec3d& p) {
  return ((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x)) / Length(b - a);
}

// How far `p` is inside the piece. Negative if it is outside.
double Depth(const PaintPiece& piece, const Vec3d& p) {
  double result = std::numeric_limits<double>::infinity();
  for (std::size_t i = 0; i < 3; ++i) {
    result = std::min(
        result, Side(ToDouble(piece.corners.at(i)), ToDouble(piece.corners.at((i + 1) % 3)), p));
  }
  return result;
}

struct Spot {
  std::size_t state = 0;
  double depth = 0;  // From the border of its piece.
};

Spot At(const std::vector<PaintPiece>& pieces, const Vec3d& p) {
  const auto found = std::ranges::max_element(
      pieces, {}, [&](const PaintPiece& piece) { return Depth(piece, p); });
  return {found->state, Depth(*found, p)};
}

// In the order in which it is written.
void AddRandomTree(std::mt19937& random, int depth, std::string& text) {
  const auto pick = [&](unsigned count) { return static_cast<unsigned>(random() % count); };
  if (depth == 0 || pick(4) == 0) {
    const std::string state = WholePaint(pick(5));
    text.append(state.rbegin(), state.rend());
    return;
  }
  const unsigned sides = 1 + pick(3);
  text.push_back("0123456789ABCDEF"[(pick(3) << 2U) | sides]);
  for (unsigned i = 0; i <= sides; ++i) {
    AddRandomTree(random, depth - 1, text);
  }
}

std::string RandomTree(std::mt19937& random) {
  std::string text;
  AddRandomTree(random, 4, text);
  std::ranges::reverse(text);
  return text;
}

PaintTarget TargetAt(const std::array<Vec3d, 3>& places) {
  return {places, {places[0] * kSize, places[1] * kSize, places[2] * kSize}};
}

std::string CopiedPaint(const std::vector<PaintPiece>& pieces, const PaintTarget& target,
                        double finest) {
  return PaintCopier(pieces).Copy(target, finest);
}

TEST(PaintTreeTest, WritesEveryState) {
  EXPECT_EQ(WholePaint(1), "4");
  EXPECT_EQ(WholePaint(2), "8");
  EXPECT_EQ(WholePaint(3), "0C");
  for (std::size_t state = 0; state < 50; ++state) {
    const std::vector<PaintPiece> pieces = Read(WholePaint(state));
    ASSERT_EQ(pieces.size(), 1U);
    EXPECT_EQ(pieces[0].state, state);
  }
}

TEST(PaintTreeTest, StaysInPlaceWhenATriangleStartsAtAnotherCorner) {
  std::mt19937 random(5);
  for (int round = 0; round < 60; ++round) {
    const std::string text = RandomTree(random);
    const std::vector<PaintPiece> before = Read(text);
    EXPECT_EQ(TurnedPaint(text, 0, 0), text);
    for (std::size_t first = 0; first < 3; ++first) {
      std::vector<PaintPiece> after;
      ASSERT_TRUE(ReadPaint(
          TurnedPaint(text, first, 7),
          {kWhole.at(first), kWhole.at((first + 1) % 3), kWhole.at((first + 2) % 3)}, after));
      ASSERT_EQ(after.size(), before.size());
      for (std::size_t i = 0; i < before.size(); ++i) {
        EXPECT_EQ(after[i].state, before[i].state == 0 ? 7 : before[i].state);
        const auto middle = [](const PaintPiece& piece) {
          return ToDouble(piece.corners[0]) + ToDouble(piece.corners[1]) +
                 ToDouble(piece.corners[2]);
        };
        EXPECT_NEAR(Length(middle(after[i]) - middle(before[i])), 0, 1e-5);
      }
    }
  }
}

TEST(PaintTreeTest, ACutAlongALineOfThePaintingNeedsNoDivision) {
  // The halves on both sides of the line from the first corner.
  const std::vector<PaintPiece> pieces = Read("841");
  ASSERT_EQ(pieces.size(), 2U);
  const std::string first =
      CopiedPaint(pieces, TargetAt({{{0, 0, 0}, {1, 0, 0}, {.5, .5, 0}}}), .1);
  const std::string second =
      CopiedPaint(pieces, TargetAt({{{0, 0, 0}, {.5, .5, 0}, {0, 1, 0}}}), .1);
  EXPECT_EQ(first.size(), 1U);
  EXPECT_EQ(second.size(), 1U);
  EXPECT_NE(first, second);
  // Seen from the back, it is still the same line.
  const std::string back = CopiedPaint(pieces, TargetAt({{{0, 0, 0}, {0, 1, 0}, {1, 0, 0}}}), .1);
  EXPECT_EQ(back.size(), 3U);
}

TEST(PaintTreeTest, PiecesKeepThePaintingToTheFinestSize) {
  constexpr double kFinest = 0.2;
  std::mt19937 random(17);
  std::uniform_real_distribution<double> share(0, 1);
  const auto place = [&] {
    const double x = share(random);
    const double y = share(random);
    return x + y > 1 ? Vec3d{1 - x, 1 - y, 0} : Vec3d{x, y, 0};
  };
  std::size_t checked = 0;
  for (int round = 0; round < 60; ++round) {
    const std::vector<PaintPiece> before = Read(RandomTree(random));
    const std::array<Vec3d, 3> places = {place(), place(), place()};
    const std::string text = CopiedPaint(before, TargetAt(places), kFinest);
    std::vector<PaintPiece> after;
    ASSERT_TRUE(ReadPaint(text, kWhole, after));
    for (int i = 0; i < 100; ++i) {
      const Vec3d spot = place();
      const Vec3d on_old =
          places[0] + (places[1] - places[0]) * spot.x + (places[2] - places[0]) * spot.y;
      const Spot expected = At(before, on_old);
      // Tiny areas may go, so there must be some of it around the spot.
      double room = expected.depth;
      for (std::size_t side = 0; side < 3; ++side) {
        room = std::min(room, std::abs(Side(places.at(side), places.at((side + 1) % 3), on_old)));
      }
      if (room * kSize < kFinest) {
        continue;
      }
      ++checked;
      EXPECT_EQ(At(after, spot).state, expected.state) << text;
    }
  }
  EXPECT_GT(checked, 1000U);
}

TEST(PaintTreeTest, ThinTrianglesStayCheap) {
  const std::vector<PaintPiece> pieces = Read("48483");
  const PaintTarget target{{{{0, .01, 0}, {.9, .01, 0}, {.45, .0101, 0}}},
                           {{{0, 0, 0}, {300, 0, 0}, {150, .01, 0}}}};
  EXPECT_LT(CopiedPaint(pieces, target, .1).size(), 1000U);
  // Without any area.
  const PaintTarget flat{{{{0, 0, 0}, {.5, 0, 0}, {1, 0, 0}}}, {{{0, 0, 0}, {5, 0, 0}, {9, 0, 0}}}};
  EXPECT_LE(CopiedPaint(pieces, flat, .1).size(), 2U);
}

}  // namespace
}  // namespace mulciber
