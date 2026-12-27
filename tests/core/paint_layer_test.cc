#include "core/view/paint_layer.h"

#include <gtest/gtest.h>

#include <memory>
#include <set>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

TEST(PaintLayerTest, FindsWhatFitsTheMesh) {
  Part part;
  part.mesh = MakeBox({1, 1, 1});
  const TriangleAttributes attributes = {{"paint_supports", {{3, 1, 0}}, "8"},
                                         {"paint_seam", {}, ""},
                                         {"face_property", {{1, 1, 0}}, "4"}};
  part.file_data = std::make_shared<const PartFileData>(
      PartFileData{part.mesh, nullptr, std::make_shared<const TriangleAttributes>(attributes), ""});
  Scene scene;
  scene.objects = {{ObjectId{1}, "", {part}, {{}}}};
  EXPECT_EQ(LayersOf(scene), (std::set{PaintLayer::kColors, PaintLayer::kSupports}));
  const SurfaceColorsPtr supports = LayerOf(part, PaintLayer::kSupports);
  ASSERT_TRUE(supports);
  EXPECT_EQ(supports->TextOf(supports->painted.at(0)), "8");
  EXPECT_FALSE(LayerOf(part, PaintLayer::kSeam));
  EXPECT_FALSE(LayerOf(part, PaintLayer::kColors));

  // It was about the old one.
  scene.objects[0].parts[0].mesh = MakeBox({2, 2, 2});
  EXPECT_EQ(LayersOf(scene), std::set{PaintLayer::kColors});
}

}  // namespace
}  // namespace mulciber
