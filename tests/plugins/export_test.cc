#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "plugins/export_file.h"
#include "plugins/import_fixture.h"

namespace mulciber {
namespace {

using ErrorKind = ExportError::Kind;

constexpr Color kRed{255, 0, 0, 255};
constexpr Color kBlue{0, 0, 255, 255};

class ExportTest : public ImportTest {
 protected:
  // A place beside a file that exists already.
  std::filesystem::path Place(std::string_view name) const {
    return Write("other.txt", "x").parent_path() / Utf8Path(name);
  }

  ExportReport MustExport(const Scene& scene, const std::filesystem::path& path,
                          const Selection& selection = {}) {
    const auto result = ExportFile(plugins_, scene, selection, path, progress_);
    if (const auto* error = std::get_if<ExportError>(&result)) {
      ADD_FAILURE() << "error " << static_cast<int>(error->kind) << ' ' << error->detail;
      return {};
    }
    return std::get<ExportReport>(result);
  }

  ErrorKind FailToExport(const Scene& scene, const std::filesystem::path& path) {
    const auto result = ExportFile(plugins_, scene, {}, path, progress_);
    const auto* const error = std::get_if<ExportError>(&result);
    if (error == nullptr) {
      ADD_FAILURE() << "it was exported";
      return ErrorKind::kUnknownFormat;
    }
    return error->kind;
  }

  static std::string Contents(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  }

  static std::ptrdiff_t FilesBeside(const std::filesystem::path& path) {
    return std::distance(std::filesystem::directory_iterator(path.parent_path()),
                         std::filesystem::directory_iterator());
  }
};

Part BoxPart(const std::string& name, const Vec3d& at = {}) {
  return {.name = name,
          .mesh = MakeSphere(10, 16, 8),
          .transform = Matrix4::Translation(at),
          .filament = {},
          .color = {},
          .surface = nullptr};
}

Object MakeObject(int id, const std::string& name, std::vector<Part> parts,
                  const std::vector<Matrix4>& places = {{}}) {
  Object object;
  object.id = ObjectId{static_cast<std::uint64_t>(id)};
  object.name = name;
  object.parts = std::move(parts);
  for (const Matrix4& place : places) {
    object.instances.push_back({.plate = 0, .transform = place});
  }
  return object;
}

Bounds BoundsOf(const Scene& scene) { return scene.WorldBounds().value_or(Bounds{}); }

void ExpectSameBounds(const Bounds& a, const Bounds& b) {
  EXPECT_LT(Length(a.minimum - b.minimum), 1e-3);
  EXPECT_LT(Length(a.maximum - b.maximum), 1e-3);
}

TEST_F(ExportTest, StlHasEveryCopyWhereItIs) {
  Matrix4 mirrored = Matrix4::Translation({100, 40, 10});
  mirrored.at(0, 0) = -2;
  Scene scene;
  scene.objects = {MakeObject(1, "Ball", {BoxPart("a")}, {{}, mirrored}),
                   MakeObject(2, "Other", {BoxPart("b", {0, 0, 50})})};
  const std::filesystem::path path = Place("Ausgabe ü.stl");
  const ExportReport report = MustExport(scene, path);
  EXPECT_EQ(report.warnings.size(), 1U);  // About the objects.
  EXPECT_FALSE(report.left_out_parts);

  const ImportedFile file = FileOf(Import(path));
  ASSERT_EQ(file.scene.objects.size(), 1U);
  const Mesh& mesh = *file.scene.objects[0].parts.at(0).mesh;
  EXPECT_EQ(mesh.triangles().size(), 3 * scene.objects[0].parts[0].mesh->triangles().size());
  // Also proves that the mirrored one isn't inside out.
  EXPECT_TRUE(CheckMesh(mesh).is_solid());
  ExpectSameBounds(BoundsOf(file.scene), BoundsOf(scene));
}

TEST_F(ExportTest, OnlyTheSelectionIsWritten) {
  Scene scene;
  scene.objects = {MakeObject(1, "Ball", {BoxPart("a")}, {{}, Matrix4::Translation({100, 0, 0})})};
  const std::filesystem::path path = Place("one.stl");
  EXPECT_TRUE(MustExport(scene, path, {{ObjectId{1}, 1}}).warnings.empty());
  const ImportedFile file = FileOf(Import(path));
  EXPECT_NEAR(BoundsOf(file.scene).center().x, 100, 1e-3);
}

TEST_F(ExportTest, ObjKeepsNamesPartsAndColors) {
  Scene scene;
  scene.filaments = {kRed, kBlue};
  Part first = BoxPart("same");
  first.filament = 0;
  Part second = BoxPart("same", {50, 0, 0});
  second.filament = 1;
  auto surface = std::make_shared<SurfaceColors>();
  surface->corners = {{3, {kRed, kRed, kRed}}};
  second.surface = surface;
  scene.objects = {MakeObject(1, "First thing", {first, second}),
                   MakeObject(2, "Second é", {BoxPart("plain", {0, 100, 0})})};
  // Many readers stop at the first space in the name of the MTL file.
  const std::filesystem::path path = Place("two things é.obj");
  EXPECT_TRUE(MustExport(scene, path).warnings.empty());

  const ImportedFile file = FileOf(Import(path));
  EXPECT_TRUE(file.warnings.empty());
  ASSERT_EQ(file.scene.objects.size(), 2U);
  const Object& object = file.scene.objects[0];
  EXPECT_EQ(object.name, "First thing");
  EXPECT_EQ(file.scene.objects[1].name, "Second é");
  ASSERT_EQ(object.parts.size(), 2U);
  EXPECT_EQ(object.parts[0].name, "same");
  EXPECT_EQ(object.parts[0].color, kRed);
  EXPECT_EQ(object.parts[0].mesh->vertices().size(),
            scene.objects[0].parts[0].mesh->vertices().size());
  EXPECT_TRUE(CheckMesh(*object.parts[1].mesh).is_solid());
  ASSERT_NE(object.parts[1].surface, nullptr);
  const auto& corners = object.parts[1].surface->corners;
  EXPECT_EQ(
      std::ranges::count(corners, std::array{kRed, kRed, kRed}, &SurfaceColors::Corners::colors),
      1);
  EXPECT_EQ(corners.size(), object.parts[1].mesh->triangles().size());
  ExpectSameBounds(BoundsOf(file.scene), BoundsOf(scene));
}

TEST_F(ExportTest, ObjKeepsColorsThatBlend) {
  Scene scene;
  Part part = BoxPart("ball");
  auto surface = std::make_shared<SurfaceColors>();
  surface->corners = {{0, {kRed, kBlue, kBlue}}};
  part.surface = surface;
  scene.objects = {MakeObject(1, "Ball", {part})};
  const std::filesystem::path path = Place("blend.obj");
  MustExport(scene, path);
  EXPECT_FALSE(std::filesystem::exists(Place("blend.mtl")));
  const ImportedFile file = FileOf(Import(path));
  const Part& result = file.scene.objects.at(0).parts.at(0);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  ASSERT_NE(result.surface, nullptr);
  ASSERT_EQ(result.surface->corners.size(), 1U);
  EXPECT_EQ(result.surface->corners[0].colors, (std::array{kRed, kBlue, kBlue}));
}

// Two objects: one with a plain part and a painted one, and one without a color.
Scene ColoredScene() {
  Scene scene;
  scene.filaments = {kRed, kBlue};
  Part first = BoxPart("red");
  first.filament = 0;
  Part second = BoxPart("painted", {50, 0, 20});
  second.filament = 1;
  auto surface = std::make_shared<SurfaceColors>();
  surface->corners = {{3, {kRed, kRed, kRed}}, {5, {kRed, kBlue, kBlue}}};
  second.surface = surface;
  scene.objects = {MakeObject(1, "First \"thing\"", {first, second}),
                   MakeObject(2, "Second é", {BoxPart("plain", {0, 100, 0})})};
  return scene;
}

// How many triangles have exactly these colors.
std::ptrdiff_t CountColors(const Part& part, const std::array<Color, 3>& colors) {
  return part.surface == nullptr
             ? 0
             : std::ranges::count(part.surface->corners, colors, &SurfaceColors::Corners::colors);
}

TEST_F(ExportTest, PlyKeepsColors) {
  const Scene scene = ColoredScene();
  const std::filesystem::path path = Place("two things é.ply");
  EXPECT_EQ(MustExport(scene, path).warnings.size(), 1U);  // About the objects.

  const ImportedFile file = FileOf(Import(path));
  ASSERT_EQ(file.scene.objects.size(), 1U);
  const Part& part = file.scene.objects[0].parts.at(0);
  const std::size_t in_one = scene.objects[0].parts[0].mesh->triangles().size();
  EXPECT_EQ(part.mesh->triangles().size(), 3 * in_one);
  EXPECT_TRUE(CheckMesh(*part.mesh).is_solid());
  EXPECT_EQ(CountColors(part, {kRed, kRed, kRed}), static_cast<std::ptrdiff_t>(in_one) + 1);
  EXPECT_EQ(CountColors(part, {kRed, kBlue, kBlue}), 1);
  ExpectSameBounds(BoundsOf(file.scene), BoundsOf(scene));
}

TEST_F(ExportTest, PlyWithoutColorsHasNone) {
  Scene scene;
  scene.objects = {MakeObject(1, "Ball", {BoxPart("a")})};
  const std::filesystem::path path = Place("ball.ply");
  EXPECT_TRUE(MustExport(scene, path).warnings.empty());
  const ImportedFile file = FileOf(Import(path));
  const Part& part = file.scene.objects.at(0).parts.at(0);
  EXPECT_FALSE(part.color);
  EXPECT_EQ(part.surface, nullptr);
}

TEST_F(ExportTest, GltfKeepsNamesSizesAndColors) {
  const Scene scene = ColoredScene();
  for (const char* name : {"two things é.glb", "two things é.gltf"}) {
    const std::filesystem::path path = Place(name);
    EXPECT_TRUE(MustExport(scene, path).warnings.empty());

    const ImportedFile file = FileOf(Import(path));
    ASSERT_EQ(file.scene.objects.size(), 2U);
    EXPECT_EQ(file.scene.objects[0].name, "First \"thing\"");
    EXPECT_EQ(file.scene.objects[1].name, "Second é");
    const Part& part = file.scene.objects[0].parts.at(0);
    const std::size_t in_one = scene.objects[0].parts[0].mesh->triangles().size();
    EXPECT_EQ(part.mesh->triangles().size(), 2 * in_one);
    EXPECT_TRUE(CheckMesh(*part.mesh).is_solid());
    EXPECT_EQ(CountColors(part, {kRed, kRed, kRed}), static_cast<std::ptrdiff_t>(in_one) + 1);
    EXPECT_EQ(CountColors(part, {kRed, kBlue, kBlue}), 1);
    EXPECT_FALSE(file.scene.objects[1].parts.at(0).color);

    EXPECT_NEAR(file.millimeters_per_unit.value_or(0), 1000, 1e-9);
    const Bounds bounds = BoundsOf(file.scene);
    EXPECT_LT(Length(bounds.minimum * 1000 - BoundsOf(scene).minimum), 1e-3);
    EXPECT_LT(Length(bounds.maximum * 1000 - BoundsOf(scene).maximum), 1e-3);
  }
  EXPECT_TRUE(std::filesystem::exists(Place("two things é.bin")));
}

TEST_F(ExportTest, SaysWhatIsLeftOut) {
  Scene scene;
  scene.filaments = {kRed, kBlue};
  Part hole = BoxPart("hole");
  hole.role = PartRole::kNegative;
  Part painted = BoxPart("painted");
  painted.filament = 0;
  auto surface = std::make_shared<SurfaceColors>();
  // Divided in two, in Bambu Studio's notation: one half in filament 2, and one not painted.
  surface->paint_text = "801";
  surface->painted = {{.triangle = 0, .length = 3, .start = 0}};
  painted.surface = surface;
  scene.objects = {MakeObject(1, "Thing", {painted, hole})};
  const ExportReport report = MustExport(scene, Place("thing.stl"));
  EXPECT_TRUE(report.left_out_parts);
  EXPECT_TRUE(report.has_approximate_paint);
  EXPECT_EQ(report.warnings.size(), 1U);
  const ImportedFile file = FileOf(Import(Place("thing.stl")));
  EXPECT_EQ(file.scene.objects.at(0).parts.at(0).mesh->triangles().size(),
            painted.mesh->triangles().size());
}

TEST_F(ExportTest, AFailedExportKeepsTheOldFile) {
  const std::filesystem::path path = Place("old.bad");
  Write("old.bad", "old");
  const auto files = FilesBeside(path);
  for (const auto& [action, kind] :
       {std::pair{"crash", ErrorKind::kPluginCrashed}, std::pair{"fail", ErrorKind::kFailed},
        // It may only write what its plugin.json lists.
        std::pair{"companion", ErrorKind::kFailed}}) {
    Scene scene;
    scene.objects = {MakeObject(1, action, {BoxPart("a")})};
    EXPECT_EQ(FailToExport(scene, path), kind) << action;
    EXPECT_EQ(Contents(path), "old");
    EXPECT_EQ(FilesBeside(path), files) << action;
  }
  Scene scene;
  scene.objects = {MakeObject(1, "fine", {BoxPart("a")})};
  MustExport(scene, path);
  EXPECT_EQ(Contents(path), "half");
}

TEST_F(ExportTest, CanBeCanceled) {
  Scene scene;
  scene.objects = {MakeObject(1, "wait", {BoxPart("a")})};
  std::thread canceler([this] {
    while (progress_.fraction < 0.5) {
      std::this_thread::yield();
    }
    progress_.canceled = true;
  });
  EXPECT_EQ(FailToExport(scene, Place("never.bad")), ErrorKind::kCanceled);
  canceler.join();
  EXPECT_FALSE(std::filesystem::exists(Place("never.bad")));
}

TEST_F(ExportTest, NeedsAKnownFormatAPlaceAndObjects) {
  Scene scene;
  EXPECT_EQ(FailToExport(scene, Place("empty.stl")), ErrorKind::kNothingToExport);
  scene.objects = {MakeObject(1, "Thing", {BoxPart("a")})};
  EXPECT_EQ(FailToExport(scene, Place("thing.xyz")), ErrorKind::kUnknownFormat);
  EXPECT_EQ(FailToExport(scene, Place("missing folder") / "thing.stl"), ErrorKind::kCannotWrite);
}

TEST_F(ExportTest, TellsWhichFilesItMayReplace) {
  EXPECT_EQ(CompanionsOf(plugins_, Place("a.b.obj")), std::vector{Place("a.b.mtl")});
  EXPECT_TRUE(CompanionsOf(plugins_, Place("a.stl")).empty());
}

}  // namespace
}  // namespace mulciber
