// Uses once each library that no code needs yet, so that a platform where it doesn't build is found
// early. Remove a test here when real code uses its library.
#include <gtest/gtest.h>
#include <meshoptimizer.h>

#include <array>

namespace {

TEST(LibrariesTest, MeshoptimizerSimplifies) {
  // A flat square of four triangles around a point in the middle, which isn't needed.
  constexpr std::array<float, 15> kVertices = {0, 0, 0, 2, 0, 0, 2, 2, 0, 0, 2, 0, 1, 1, 0};
  constexpr std::array<unsigned int, 12> kIndices = {0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4};
  std::array<unsigned int, 12> result{};
  EXPECT_EQ(meshopt_simplify(result.data(), kIndices.data(), kIndices.size(), kVertices.data(), 5,
                             3 * sizeof(float), 6, 0.01F),
            6U);
}

}  // namespace
