#include "plugins/slicer_file.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/primitives.h"
#include "core/io/project_reader.h"
#include "plugins/import_fixture.h"

namespace mulciber {
namespace {

Part MakePart(MeshPtr mesh, PartRole role) {
  Part part;
  part.mesh = std::move(mesh);
  part.role = role;
  return part;
}

Object MakeObject(int id, const std::string& name, std::vector<Part> parts) {
  Object object;
  object.id = ObjectId{static_cast<std::uint64_t>(id)};
  object.name = name;
  object.parts = std::move(parts);
  object.instances.push_back(
      {.plate = 0, .transform = Matrix4::Translation({static_cast<double>(50 * id), 0, 0})});
  return object;
}

double Volume(const Mesh& mesh) {
  double sum = 0;
  for (const Triangle& corners : mesh.triangles()) {
    const Vec3d a = ToDouble(mesh.vertices()[corners[0]]);
    const Vec3d b = ToDouble(mesh.vertices()[corners[1]]);
    const Vec3d c = ToDouble(mesh.vertices()[corners[2]]);
    sum += Dot(a, Cross(b, c)) / 6;
  }
  return sum;
}

class SlicerFileTest : public ImportTest {
 protected:
  SlicerFileTest() {
    const MeshPtr box = MakeBox({20, 20, 20});
    const MeshPtr hole = MakeBox({10, 10, 40});
    scene_.objects = {
        MakeObject(1, "Plain", {MakePart(box, PartRole::kNormal)}),
        MakeObject(2, "With a hole",
                   {MakePart(box, PartRole::kNormal), MakePart(hole, PartRole::kNegative)})};
  }

  std::filesystem::path Place(std::string_view name) const {
    return Write("other.txt", "x").parent_path() / Utf8Path(name);
  }

  std::variant<SlicerFileReport, ExportError> WriteTo(const std::filesystem::path& path) {
    return WriteForSlicer(plugins_, scene_, path, "1.2.3", progress_);
  }

  Scene scene_;
};

TEST_F(SlicerFileTest, APlainProjectHasItsHolesCut) {
  const auto path = Place("模 a.3mf");
  const auto result = WriteTo(path);
  ASSERT_TRUE(std::holds_alternative<SlicerFileReport>(result));
  EXPECT_TRUE(std::get<SlicerFileReport>(result).uncut.empty());
  EXPECT_FALSE(std::get<SlicerFileReport>(result).left_out_parts);
  const auto read = LoadProject(path, progress_);
  const auto* const project = std::get_if<LoadedProject>(&read);
  ASSERT_NE(project, nullptr);
  EXPECT_FALSE(project->is_bambu_project);
  ASSERT_EQ(project->scene.objects.size(), 2U);
  EXPECT_EQ(project->scene.objects[1].name, "With a hole");
  ASSERT_EQ(project->scene.objects[1].parts.size(), 1U);
  EXPECT_NEAR(Volume(*project->scene.objects[1].parts[0].mesh), 8000 - 2000, 1);
  // The document is as it was.
  EXPECT_EQ(scene_.objects[1].parts.size(), 2U);
}

TEST_F(SlicerFileTest, AnStlHasItsHolesCut) {
  const auto path = Place("a.stl");
  ASSERT_TRUE(std::holds_alternative<SlicerFileReport>(WriteTo(path)));
  const ImportedFile file = FileOf(Import(path));
  double volume = 0;
  for (const Object& object : file.scene.objects) {
    for (const Part& part : object.parts) {
      volume += Volume(*part.mesh);
    }
  }
  EXPECT_NEAR(volume, 8000 + 6000, 1);
}

TEST_F(SlicerFileTest, SaysWhatTheFileDoesNotHave) {
  // Nothing would be left of this one.
  scene_.objects.push_back(MakeObject(3, "All hole",
                                      {MakePart(MakeBox({5, 5, 5}), PartRole::kNormal),
                                       MakePart(MakeBox({9, 9, 9}), PartRole::kNegative)}));
  scene_.objects[0].parts.push_back(MakePart(MakeBox({5, 5, 5}), PartRole::kModifier));
  const auto result = WriteTo(Place("b.3mf"));
  ASSERT_TRUE(std::holds_alternative<SlicerFileReport>(result));
  EXPECT_EQ(std::get<SlicerFileReport>(result).uncut, std::vector<std::string>{"All hole"});
  EXPECT_TRUE(std::get<SlicerFileReport>(result).left_out_parts);
}

TEST_F(SlicerFileTest, CanBeCanceledAndFail) {
  progress_.canceled = true;
  auto result = WriteTo(Place("c.3mf"));
  ASSERT_TRUE(std::holds_alternative<ExportError>(result));
  EXPECT_EQ(std::get<ExportError>(result).kind, ExportError::Kind::kCanceled);
  progress_.canceled = false;
  result = WriteTo(Place("missing folder/c.3mf"));
  ASSERT_TRUE(std::holds_alternative<ExportError>(result));
  EXPECT_EQ(std::get<ExportError>(result).kind, ExportError::Kind::kCannotWrite);
  scene_.objects.clear();
  result = WriteTo(Place("c.3mf"));
  ASSERT_TRUE(std::holds_alternative<ExportError>(result));
  EXPECT_EQ(std::get<ExportError>(result).kind, ExportError::Kind::kNothingToExport);
}

}  // namespace
}  // namespace mulciber
