#include "core/document/document.h"

#include <gtest/gtest.h>

#include <string>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

void AddBox(Document& document, const std::string& name) {
  Scene scene = *document.scene();
  scene.objects.push_back({document.NewId(), name, MakeBox({1, 1, 1}), {}});
  document.Commit("Add " + name, scene);
}

TEST(DocumentTest, UndoAndRedoGiveBackExactlyTheSameScene) {
  Document document;
  AddBox(document, "A");
  const ScenePtr one = document.scene();
  AddBox(document, "B");
  const ScenePtr two = document.scene();

  EXPECT_EQ(document.undo_name(), "Add B");
  EXPECT_TRUE(document.Undo());
  EXPECT_EQ(document.scene(), one);
  EXPECT_EQ(document.undo_name(), "Add A");
  EXPECT_EQ(document.redo_name(), "Add B");
  EXPECT_TRUE(document.Redo());
  EXPECT_EQ(document.scene(), two);
}

TEST(DocumentTest, NothingToUndoOrRedoAtFirst) {
  Document document;
  EXPECT_FALSE(document.Undo());
  EXPECT_FALSE(document.Redo());
  EXPECT_FALSE(document.undo_name().has_value());
  EXPECT_FALSE(document.redo_name().has_value());
  EXPECT_TRUE(document.scene()->objects.empty());
}

TEST(DocumentTest, ANewChangeForgetsTheStepsThatCouldBeRedone) {
  Document document;
  AddBox(document, "A");
  document.Undo();
  AddBox(document, "B");
  EXPECT_FALSE(document.Redo());
  EXPECT_EQ(document.scene()->objects.at(0).name, "B");
}

TEST(DocumentTest, NeverUsesAnIdTwice) {
  Document document;
  AddBox(document, "A");
  const ObjectId first = document.scene()->objects.at(0).id;
  document.Undo();
  AddBox(document, "B");
  EXPECT_NE(document.scene()->objects.at(0).id, first);
}

TEST(DocumentTest, CopiesOfASceneShareTheirMeshes) {
  Document document;
  AddBox(document, "A");
  const Scene copy = *document.scene();
  EXPECT_EQ(copy.objects.at(0).mesh, document.scene()->objects.at(0).mesh);
}

TEST(SceneTest, BoundsIncludeWhereObjectsAre) {
  Scene scene;
  EXPECT_FALSE(scene.WorldBounds().has_value());
  scene.objects.push_back({ObjectId{1}, "A", MakeBox({2, 2, 2}), {}});
  scene.objects.push_back({ObjectId{2}, "B", MakeBox({2, 2, 2}), Matrix4::Translation({10, 0, 5})});
  EXPECT_EQ(scene.WorldBounds(), (Bounds{{-1, -1, 0}, {11, 1, 7}}));
}

}  // namespace
}  // namespace mulciber
