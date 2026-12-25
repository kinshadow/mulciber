#include "core/document/document.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

Object MakeObject(ObjectId id, const std::string& name, MeshPtr mesh) {
  Part part;
  part.name = name;
  part.mesh = std::move(mesh);
  return {id, name, {std::move(part)}, {Instance{}}};
}

void AddBox(Document& document, const std::string& name) {
  Scene scene = *document.scene();
  scene.objects.push_back(MakeObject(document.NewId(), name, MakeBox({1, 1, 1})));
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

TEST(DocumentTest, UndoingRandomChangesGivesBackEveryScene) {
  std::mt19937 random(1);  // NOLINT(cert-msc51-cpp): the same on every run.
  Document document;
  std::vector<ScenePtr> scenes = {document.scene()};
  for (int i = 0; i < 300; ++i) {
    Scene scene = *document.scene();
    const std::size_t choice = random() % 4;
    if (scene.objects.empty() || choice == 0) {
      scene.objects.push_back(MakeObject(document.NewId(), "A", MakeBox({1, 1, 1})));
    } else {
      const auto index = static_cast<std::ptrdiff_t>(random() % scene.objects.size());
      Object& object = scene.objects[static_cast<std::size_t>(index)];
      if (choice == 1) {
        scene.objects.erase(scene.objects.begin() + index);
      } else if (choice == 2) {
        object.instances.push_back(object.instances.front());
      } else {
        object.instances.front().transform = Matrix4::Translation({static_cast<double>(i), 0, 0});
      }
    }
    document.Commit("Change", std::move(scene));
    scenes.push_back(document.scene());
  }
  // Compares the contents, not only that it is the same object.
  std::vector<Scene> copies;
  copies.reserve(scenes.size());
  for (const ScenePtr& scene : scenes) {
    copies.push_back(*scene);
  }
  for (std::size_t i = scenes.size() - 1; i > 0; --i) {
    ASSERT_TRUE(document.Undo());
    ASSERT_EQ(*document.scene(), copies[i - 1]);
  }
  EXPECT_FALSE(document.Undo());
  for (std::size_t i = 1; i < scenes.size(); ++i) {
    ASSERT_TRUE(document.Redo());
    ASSERT_EQ(*document.scene(), copies[i]);
  }
}

TEST(DocumentTest, ForgetsTheOldestStepsWhenTheyNeedTooMuchMemory) {
  Document document;
  const MeshPtr large = MakeSphere(10, 200, 100);
  // Each step replaces a mesh, so that only the history needs the old one.
  const auto replace = [&document] {
    Scene scene = *document.scene();
    scene.objects = {MakeObject(document.NewId(), "Sphere", MakeSphere(10, 200, 100))};
    document.Commit("Replace", std::move(scene));
  };
  const auto undo_all = [&document] {
    int steps = 0;
    while (document.Undo()) {
      ++steps;
    }
    return steps;
  };
  document.SetUndoMemory(large->size_bytes() * 7 / 2);
  for (int i = 0; i < 10; ++i) {
    replace();
  }
  EXPECT_EQ(undo_all(), 3);

  // One step can always be undone.
  document.Reset({});
  replace();
  replace();
  document.SetUndoMemory(1);
  EXPECT_EQ(undo_all(), 1);

  // Steps that share their meshes with the current scene need little.
  document.Reset({});
  document.SetUndoMemory(large->size_bytes());
  replace();
  for (int i = 0; i < 200; ++i) {
    Scene scene = *document.scene();
    scene.objects.front().name = std::to_string(i);
    document.Commit("Rename", std::move(scene));
  }
  EXPECT_EQ(undo_all(), 201);
}

TEST(DocumentTest, CopiesOfASceneShareTheirMeshes) {
  Document document;
  AddBox(document, "A");
  const Scene copy = *document.scene();
  EXPECT_EQ(copy.objects.at(0).parts.at(0).mesh, document.scene()->objects.at(0).parts.at(0).mesh);
}

TEST(SceneTest, BoundsIncludeWhereObjectsAre) {
  Scene scene;
  EXPECT_FALSE(scene.WorldBounds().has_value());
  scene.objects.push_back(MakeObject(ObjectId{1}, "A", MakeBox({2, 2, 2})));
  scene.objects.push_back(MakeObject(ObjectId{2}, "B", MakeBox({2, 2, 2})));
  scene.objects.back().instances.push_back({0, Matrix4::Translation({10, 0, 5})});
  EXPECT_EQ(scene.WorldBounds(), (Bounds{{-1, -1, 0}, {11, 1, 7}}));
}

TEST(SceneTest, PlatesLieInRowsWithGaps) {
  Scene scene;
  scene.plate_width_mm = 100;
  scene.plate_depth_mm = 50;
  scene.plates.resize(5);  // So three columns.
  EXPECT_EQ(scene.PlateOrigin(0), (Vec3d{0, 0, 0}));
  EXPECT_EQ(scene.PlateOrigin(2), (Vec3d{240, 0, 0}));
  EXPECT_EQ(scene.PlateOrigin(4), (Vec3d{120, -60, 0}));
  EXPECT_EQ(scene.PlateBounds(), (Bounds{{0, -60, 0}, {340, 50, 0}}));
}

TEST(SceneTest, FilamentGivesThePartItsColor) {
  Scene scene;
  scene.filaments = {{1, 2, 3, 255}};
  Part part;
  EXPECT_FALSE(scene.PartColor(part).has_value());
  part.color = Color{9, 9, 9, 255};
  part.filament = 0;
  EXPECT_EQ(scene.PartColor(part), (Color{1, 2, 3, 255}));
  part.filament = 7;  // Doesn't exist.
  EXPECT_EQ(scene.PartColor(part), (Color{9, 9, 9, 255}));
}

TEST(DocumentTest, ResetForgetsTheHistoryAndGivesNewIds) {
  Document document;
  AddBox(document, "A");
  const ObjectId first = document.scene()->objects.at(0).id;
  document.Reset(*document.scene());
  EXPECT_FALSE(document.undo_name().has_value());
  EXPECT_NE(document.scene()->objects.at(0).id, first);
}

TEST(SceneTest, KnowsWhatSticksOutOverThePlate) {
  Scene scene;
  scene.objects.push_back(MakeObject(ObjectId{1}, "A", MakeBox({20, 20, 20})));
  Object& object = scene.objects.front();
  EXPECT_TRUE(scene.IsOutsidePlate(object, {0, Matrix4::Translation({250, 100, 0})}));
  EXPECT_FALSE(scene.IsOutsidePlate(object, {0, Matrix4::Translation({100, 100, 0})}));
  object.parts.front().role = PartRole::kModifier;
  EXPECT_FALSE(scene.IsOutsidePlate(object, {0, Matrix4::Translation({250, 100, 0})}));
}

}  // namespace
}  // namespace mulciber
