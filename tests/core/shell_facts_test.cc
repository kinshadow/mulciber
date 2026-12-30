#include "core/geometry/shell_facts.h"

#include <gtest/gtest.h>

#include "mesh_shapes.h"

namespace mulciber {
namespace {

std::vector<ShellFacts> FactsOf(const Shape& shape, const Matrix4& world = {}) {
  return FindShellFacts(MeshElements(shape.ToMesh()), world);
}

TEST(ShellFactsTest, SizesAreThoseInTheWorld) {
  Shape shape = BoxShape({0, 0, 0}, {10, 20, 30});
  shape.Add(BoxShape({50, 0, 0}, {51, 1, 1}));
  Matrix4 world = Matrix4::Translation({5, 0, 0});
  world.at(0, 0) = -2;  // Mirrored, which must not make them inside out.
  const auto facts = FactsOf(shape, world);
  ASSERT_EQ(facts.size(), 2U);
  EXPECT_EQ(facts[0].triangle_count, 12U);
  EXPECT_EQ(facts[0].bounds.size(), (Vec3d{20, 20, 30}));
  EXPECT_NEAR(facts[0].volume_mm3, 12'000, 1e-6);
  EXPECT_EQ(facts[0].LongestSide(), 30);
  EXPECT_NEAR(facts[1].volume_mm3, 2, 1e-6);
  EXPECT_FALSE(facts[0].is_faulty() || facts[1].is_faulty());
}

TEST(ShellFactsTest, CountsHolesOfEachShell) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin(), shape.triangles.begin() + 4);  // Both ends.
  shape.Add(BoxShape({20, 0, 0}, {30, 10, 10}));
  shape.Add(BoxShape({40, 0, 0}, {50, 10, 10}));
  shape.triangles.pop_back();
  const auto facts = FactsOf(TakenApart(shape));
  ASSERT_EQ(facts.size(), 3U);
  EXPECT_EQ(facts[0].holes, 2U);
  EXPECT_EQ(facts[0].volume_mm3, 0);
  EXPECT_EQ(facts[1].holes, 0U);
  EXPECT_EQ(facts[2].holes, 1U);
}

TEST(ShellFactsTest, TellsCavitiesFromWhatIsInsideOut) {
  Shape cavity = BoxShape({2, 2, 2}, {8, 8, 8});
  cavity.TurnOver();
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.Add(cavity);
  shape.Add(BoxShape({4, 4, 4}, {6, 6, 6}));  // Loose, in the cavity.
  auto facts = FactsOf(shape);
  ASSERT_EQ(facts.size(), 3U);
  EXPECT_EQ(facts[0].place, ShellFacts::Place::kOutside);
  EXPECT_EQ(facts[1].place, ShellFacts::Place::kCavity);
  EXPECT_FALSE(facts[1].is_faulty());
  EXPECT_EQ(facts[2].place, ShellFacts::Place::kOutside);
  EXPECT_FALSE(facts[2].is_faulty());

  cavity.Add(BoxShape({20, 0, 0}, {30, 10, 10}));
  cavity.Add(BoxShape({22, 2, 2}, {28, 8, 8}));
  facts = FactsOf(cavity);
  EXPECT_TRUE(facts[0].is_inside_out);
  EXPECT_EQ(facts[2].place, ShellFacts::Place::kInside);
}

TEST(ShellFactsTest, CountsOtherFaults) {
  Shape turned = BoxShape({0, 0, 0}, {10, 10, 10});
  std::swap(turned.triangles[0][1], turned.triangles[0][2]);
  EXPECT_EQ(FactsOf(turned)[0].misfacing_edges, 3U);

  Shape twice = BoxShape({0, 0, 0}, {10, 10, 10});
  twice.triangles.push_back(twice.triangles[0]);
  std::size_t duplicates = 0;
  std::size_t crowded = 0;
  for (const ShellFacts& facts : FactsOf(twice)) {
    duplicates += facts.duplicate_faces;
    crowded += facts.crowded_edges;
  }
  EXPECT_EQ(duplicates, 1U);
  EXPECT_GE(crowded, 3U);
}

TEST(ShellFactsTest, SolidsThatTouchAtAnEdgeAreFine) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.Add(BoxShape({10, 10, 0}, {20, 20, 10}));
  const auto facts = FactsOf(shape);
  ASSERT_EQ(facts.size(), 2U);
  EXPECT_FALSE(facts[0].is_faulty());
  EXPECT_FALSE(facts[1].is_faulty());
  EXPECT_NEAR(facts[1].volume_mm3, 1000, 1e-6);
}

}  // namespace
}  // namespace mulciber
