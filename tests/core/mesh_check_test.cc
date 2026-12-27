#include "core/geometry/mesh_check.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

struct Lists {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
};

Lists BoxLists() {
  const MeshPtr box = MakeBox({2, 2, 2});
  return {{box->vertices().begin(), box->vertices().end()},
          {box->triangles().begin(), box->triangles().end()}};
}

MeshReport Check(Lists lists) {
  auto mesh = Mesh::Create(std::move(lists.vertices), std::move(lists.triangles));
  if (!std::holds_alternative<MeshPtr>(mesh)) {
    ADD_FAILURE() << "not a mesh";
    return {};
  }
  return CheckMesh(*std::get<MeshPtr>(mesh));
}

TEST(MeshCheckTest, FindsNothingWrongWithSolids) {
  for (const MeshPtr& mesh : {MakeBox({1, 2, 3}), MakeSphere(5, 32, 16)}) {
    const MeshReport report = CheckMesh(*mesh);
    EXPECT_TRUE(report.is_solid());
    EXPECT_EQ(report.flat_faces, 0U);
  }
}

TEST(MeshCheckTest, AcceptsSolidsThatTouch) {
  // Two boxes that share a whole side, each with corners of its own.
  Lists boxes = BoxLists();
  const std::size_t corners = boxes.vertices.size();
  const std::size_t count = boxes.triangles.size();
  for (std::size_t i = 0; i < corners; ++i) {
    const Vec3f corner = boxes.vertices[i];
    boxes.vertices.push_back({corner.x + 2, corner.y, corner.z});
  }
  const auto first = static_cast<std::uint32_t>(corners);
  for (std::size_t i = 0; i < count; ++i) {
    const Triangle t = boxes.triangles[i];
    boxes.triangles.push_back({t[0] + first, t[1] + first, t[2] + first});
  }
  EXPECT_TRUE(Check(boxes).is_solid());
  // A second copy of the same box in the same place is a fault.
  for (std::size_t i = 0; i < count; ++i) {
    boxes.triangles.push_back(boxes.triangles[i]);
  }
  EXPECT_FALSE(Check(boxes).is_solid());
}

TEST(MeshCheckTest, FindsAMissingTriangle) {
  Lists box = BoxLists();
  box.triangles.pop_back();
  const MeshReport report = Check(box);
  EXPECT_FALSE(report.is_solid());
  ASSERT_EQ(report.holes.size(), 1U);
  EXPECT_EQ(report.holes[0].outline.size(), 3U);
  EXPECT_TRUE(report.holes[0].is_loop);
  EXPECT_NEAR(report.holes[0].LengthMm(), 4 + 2 * std::sqrt(2), 1e-6);
}

TEST(MeshCheckTest, TellsHolesApartThatTouchAtACorner) {
  // Six triangles around a corner, with every second one missing.
  const Lists fan{
      {{0, 0, 0}, {2, 0, 0}, {1, 2, 0}, {-1, 2, 0}, {-2, 0, 0}, {-1, -2, 0}, {1, -2, 0}},
      {{0, 1, 2}, {0, 3, 4}, {0, 5, 6}}};
  const MeshReport report = Check(fan);
  ASSERT_EQ(report.holes.size(), 3U);
  for (const MeshReport::Hole& hole : report.holes) {
    EXPECT_EQ(hole.outline.size(), 3U);
    EXPECT_TRUE(hole.is_loop);
  }
}

TEST(MeshCheckTest, SortsHolesByLength) {
  Lists sphere;
  const MeshPtr mesh = MakeSphere(10, 32, 16);
  sphere.vertices.assign(mesh->vertices().begin(), mesh->vertices().end());
  for (const Triangle& triangle : mesh->triangles()) {
    const auto height = [&](std::size_t i) { return mesh->vertices()[triangle.at(i)].z; };
    const bool is_top = height(0) > 19 && height(1) > 19 && height(2) > 19;
    const bool is_bottom = height(0) < 5 && height(1) < 5 && height(2) < 5;
    if (!is_top && !is_bottom) {
      sphere.triangles.push_back(triangle);
    }
  }
  const MeshReport report = Check(sphere);
  ASSERT_EQ(report.holes.size(), 2U);
  EXPECT_LT(report.holes[0].outline[0].z, 10);
  EXPECT_GT(report.holes[1].outline[0].z, 10);
}

TEST(MeshCheckTest, JoinsCornersAtTheSamePlace) {
  const Lists box = BoxLists();
  Lists separate;  // As in an STL file.
  for (const Triangle& triangle : box.triangles) {
    const auto first = static_cast<std::uint32_t>(separate.vertices.size());
    for (const std::uint32_t vertex : triangle) {
      separate.vertices.push_back(box.vertices[vertex]);
      if (separate.vertices.back().x == 0 && separate.vertices.size() % 2 == 0) {
        separate.vertices.back().x = -0.0F;
      }
    }
    separate.triangles.push_back({first, first + 1, first + 2});
  }
  EXPECT_TRUE(Check(separate).is_solid());
}

TEST(MeshCheckTest, FindsEdgesWithMoreThanTwoFaces) {
  Lists box = BoxLists();
  // A fin on one edge.
  const Triangle first = box.triangles.front();
  box.vertices.push_back({50, 50, 50});
  box.triangles.push_back(
      {first[0], first[1], static_cast<std::uint32_t>(box.vertices.size() - 1)});
  const MeshReport report = Check(box);
  EXPECT_EQ(report.crowded_edges.size(), 1U);
  // The other two edges of the fin are open, but don't surround anything.
  ASSERT_EQ(report.holes.size(), 1U);
  EXPECT_FALSE(report.holes[0].is_loop);
  EXPECT_EQ(report.holes[0].outline.size(), 3U);
}

TEST(MeshCheckTest, FindsFacesThatFaceTheWrongWay) {
  Lists box = BoxLists();
  std::swap(box.triangles[0][0], box.triangles[0][1]);
  const MeshReport one = Check(box);
  EXPECT_EQ(one.misfacing_edges, 3U);
  EXPECT_FALSE(one.is_inside_out);

  box = BoxLists();
  for (Triangle& triangle : box.triangles) {
    std::swap(triangle[0], triangle[1]);
  }
  const MeshReport all = Check(box);
  EXPECT_EQ(all.misfacing_edges, 0U);
  EXPECT_TRUE(all.is_inside_out);
  EXPECT_FALSE(all.is_solid());
}

TEST(MeshCheckTest, FindsDuplicateAndFlatFaces) {
  Lists box = BoxLists();
  box.triangles.push_back(box.triangles[3]);
  const Triangle& first = box.triangles[0];
  box.triangles.push_back({first[0], first[1], first[1]});
  const MeshReport report = Check(box);
  EXPECT_EQ(report.duplicate_faces, 1U);
  EXPECT_EQ(report.flat_faces, 1U);
  EXPECT_TRUE(report.holes.empty());

  Lists flat = BoxLists();
  flat.triangles.push_back({first[0], first[0], first[0]});
  EXPECT_TRUE(Check(flat).is_solid());
}

}  // namespace
}  // namespace mulciber
