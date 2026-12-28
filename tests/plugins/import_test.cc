#include <gtest/gtest.h>

#include <QCoreApplication>
#include <bit>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "plugins/import_file.h"
#include "plugins/import_fixture.h"

namespace mulciber {
namespace {

using Clock = std::chrono::steady_clock;

void Append(std::string& bytes, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    bytes += static_cast<char>(value >> (8 * i) & 0xFFU);
  }
}

std::string BinaryStl(const Mesh& mesh, std::string header = "made by a test") {
  header.resize(80, ' ');
  std::string bytes = header;
  bytes.reserve(84 + mesh.triangles().size() * 50);
  Append(bytes, static_cast<std::uint32_t>(mesh.triangles().size()));
  for (const Triangle& triangle : mesh.triangles()) {
    bytes.append(12, '\0');
    for (const std::uint32_t vertex : triangle) {
      const Vec3f& v = mesh.vertices()[vertex];
      for (const float value : {v.x, v.y, v.z}) {
        Append(bytes, std::bit_cast<std::uint32_t>(value));
      }
    }
    bytes.append(2, '\0');
  }
  return bytes;
}

TEST_F(ImportTest, FindsPlugins) {
  ASSERT_EQ(plugins_.plugins().size(), 7U);
  EXPECT_EQ(plugins_.plugins().back().name, "SVG");
  EXPECT_TRUE(plugins_.plugins().back().Reads("svg"));
  EXPECT_FALSE(plugins_.plugins().back().Reads("obj"));
}

TEST_F(ImportTest, LeavesOutPluginsForAnotherVersion) {
  const std::filesystem::path other = folder_ / "other";
  std::filesystem::create_directories(other / "future");
  std::ofstream(other / "future" / "plugin.json")
      << R"({"id": "a", "name": "A", "interface": "7.0", "kind": "native", "entry": "a"})";
  std::filesystem::create_directories(other / "broken");
  std::ofstream(other / "broken" / "plugin.json") << "{";
  EXPECT_TRUE(PluginList({{}, other}).plugins().empty());
}

TEST_F(ImportTest, ReadsBinaryStlAndJoinsItsCorners) {
  const MeshPtr sphere = MakeSphere(10, 32, 16);
  // Many programs write binary files that begin like text.
  for (const char* header : {"made by a test", "solid but binary"}) {
    const ImportedFile file = FileOf(Import(Write("Kugel ü.stl", BinaryStl(*sphere, header))));
    ASSERT_EQ(file.scene.objects.size(), 1U);
    EXPECT_EQ(file.scene.objects[0].name, "Kugel ü");
    const Mesh& mesh = *file.scene.objects[0].parts.at(0).mesh;
    EXPECT_EQ(mesh.vertices().size(), sphere->vertices().size());
    EXPECT_EQ(mesh.triangles().size(), sphere->triangles().size());
    EXPECT_TRUE(CheckMesh(mesh).is_solid());
    EXPECT_FALSE(file.millimeters_per_unit.has_value());
    EXPECT_TRUE(file.warnings.empty());
  }
}

constexpr std::string_view kTextStl = R"(solid First thing
  facet normal 0 0 1
    outer loop
      vertex 0 0 0
      vertex 1.5e1 0 0
      vertex 0 +2 -0.0
    endloop
  endfacet
endsolid First thing
SOLID second
FACET NORMAL 0 0 1 OUTER LOOP VERTEX 0 0 5 VERTEX 1 0 5 VERTEX 0 1 5 ENDLOOP ENDFACET
ENDSOLID
)";

TEST_F(ImportTest, ReadsTextStlWithSeveralSolids) {
  const ImportedFile file = FileOf(Import(Write("two.stl", kTextStl)));
  ASSERT_EQ(file.scene.objects.size(), 2U);
  EXPECT_EQ(file.scene.objects[0].name, "First thing");
  EXPECT_EQ(file.scene.objects[1].name, "second");
  EXPECT_EQ(file.scene.objects[0].parts.at(0).mesh->vertices()[1], (Vec3f{15, 0, 0}));
}

TEST_F(ImportTest, KnowsFilesByTheirContents) {
  EXPECT_EQ(FileOf(Import(Write("wrong.bad", BinaryStl(*MakeBox({1, 2, 3}))))).scene.objects.size(),
            1U);
  EXPECT_EQ(FileOf(Import(Write("none", kTextStl))).scene.objects.size(), 2U);
  EXPECT_EQ(ErrorOf(Import(Write("notes.txt", "Hello"))), Kind::kUnknownFormat);
}

TEST_F(ImportTest, DamagedStlFilesGiveAnErrorOrAWarning) {
  const std::string whole = BinaryStl(*MakeBox({10, 10, 10}));
  const ImportedFile cut = FileOf(Import(Write("cut.stl", whole.substr(0, whole.size() - 70))));
  EXPECT_EQ(cut.scene.objects.at(0).parts.at(0).mesh->triangles().size(), 10U);
  EXPECT_EQ(cut.warnings.size(), 1U);

  std::string huge = whole;
  huge.replace(80, 4, "\xff\xff\xff\xff");
  EXPECT_EQ(FileOf(Import(Write("huge.stl", huge))).warnings.size(), 1U);

  std::string infinite = whole;
  infinite.replace(84 + 12, 4, std::string("\0\0\x80\x7f", 4));
  for (const std::string& bad :
       {infinite, std::string("abc"), std::string(), whole.substr(0, 84),
        std::string("solid a facet outer loop vertex 1 2 x"),
        std::string("solid a facet outer loop vertex 1 2 3 vertex 1 2 3 endfacet"),
        std::string("solid a facet outer loop vertex 1 2 3 vertex 1 2 3")}) {
    ErrorOf(Import(Write("bad.stl", bad)));
  }
}

TEST_F(ImportTest, GetsWhatThePluginGives) {
  const ImportedFile file = FileOf(Misbehave("nothing"));
  EXPECT_EQ(file.millimeters_per_unit, 25.4);
  EXPECT_EQ(file.warnings, std::vector<std::string>{"a warning"});
  ASSERT_EQ(file.scene.objects.size(), 1U);
  EXPECT_EQ(file.scene.objects[0].name, "Thing");
  EXPECT_EQ(file.scene.objects[0].parts.at(0).name, "Part of it");
  EXPECT_EQ(file.scene.objects[0].parts.at(0).color, (Color{255, 0, 0, 255}));
}

TEST_F(ImportTest, TurnsPartsAndCopiesAsThePluginSays) {
  // A corner of 10 mm with y up, and a copy 100 mm above it.
  const ImportedFile file = FileOf(Misbehave("copies"));
  ASSERT_EQ(file.scene.objects.size(), 1U);
  const Object& object = file.scene.objects[0];
  ASSERT_EQ(object.instances.size(), 2U);
  EXPECT_EQ(object.instances[0].transform, Matrix4());
  const Vec3d origin = object.instances[1].transform.TransformPoint({0, 0, 0});
  EXPECT_LT(Length(origin - Vec3d{0, 0, 100}), 1e-9);
  const Bounds own = object.parts.at(0).mesh->bounds();
  EXPECT_EQ(own.minimum, (Vec3d{0, -10, 0}));
  EXPECT_EQ(own.maximum, (Vec3d{10, 0, 10}));
  // The distance grows with the unit.
  const Bounds large = PlaceImported(file, 10).WorldBounds().value_or(Bounds{});
  EXPECT_LT(Length(large.size() - Vec3d{100, 100, 1100}), 1e-3);
}

TEST_F(ImportTest, APluginThatCrashesGivesAnError) {
  const Result result = Misbehave("crash");
  EXPECT_EQ(ErrorOf(result), Kind::kPluginCrashed);
  EXPECT_EQ(std::get<LoadError>(result).detail, "Bad");
}

TEST_F(ImportTest, APluginMayNotTakeAllMemory) {
  EXPECT_EQ(ErrorOf(Misbehave("memory", {.memory_limit = 300 << 20})), Kind::kOutOfMemory);
  EXPECT_EQ(ErrorOf(Misbehave("flood", {.memory_limit = 300 << 20})), Kind::kOutOfMemory);
}

TEST_F(ImportTest, WrongResultsGiveAnError) {
  EXPECT_EQ(ErrorOf(Misbehave("wrong index")), Kind::kDamaged);
  EXPECT_EQ(ErrorOf(Misbehave("flat copy")), Kind::kDamaged);
  EXPECT_EQ(ErrorOf(Misbehave("empty")), Kind::kNothingToShow);
  EXPECT_EQ(ErrorOf(Misbehave("something else")), Kind::kImportFailed);
}

TEST_F(ImportTest, PluginsCanReadOnlyFilesBesideTheModel) {
  std::ofstream(folder_ / "neighbor.txt") << "outside";
  Write("neighbor.txt", "beside");
  EXPECT_EQ(FileOf(Misbehave("neighbor")).scene.objects.size(), 1U);
}

TEST_F(ImportTest, CancelingEndsAnImportSoonEvenIfThePluginHangs) {
  for (const char* action : {"wait", "hang"}) {
    progress_.canceled = false;
    progress_.fraction = 0;
    std::thread user([this] {
      while (progress_.fraction < 0.5) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
      progress_.canceled = true;
    });
    const Clock::time_point start = Clock::now();
    EXPECT_EQ(ErrorOf(Misbehave(action)), Kind::kCanceled);
    EXPECT_LT(Clock::now() - start, std::chrono::seconds(10));
    user.join();
  }
}

TEST_F(ImportTest, SaysWhenMulciberItselfIsIncomplete) {
  const std::filesystem::path file = Write("a.stl", kTextStl);
  EXPECT_EQ(
      ErrorOf(ImportFile(PluginList({folder_ / "missing", folder_ / "plugins"}), file, progress_)),
      Kind::kNoWorker);
  EXPECT_EQ(ErrorOf(ImportFile(PluginList(), file, progress_)), Kind::kUnknownFormat);
}

TEST_F(ImportTest, PlacesTheModelOnThePlateInMillimeters) {
  const ImportedFile file =
      FileOf(Import(Write("small.stl", BinaryStl(*MakeBox({0.02, 0.01, 0.03})))));
  EXPECT_TRUE(file.NeedsUnit());
  EXPECT_NEAR(file.LargestSide(), 0.03, 1e-6);
  const Scene scene = PlaceImported(file, 1000);
  const Bounds bounds = scene.WorldBounds().value_or(Bounds{});
  EXPECT_NEAR(bounds.size().x, 20, 1e-4);
  EXPECT_NEAR(bounds.minimum.z, 0, 1e-4);
  EXPECT_NEAR(bounds.center().x, 128, 1e-4);
  EXPECT_NEAR(bounds.center().y, 128, 1e-4);
  EXPECT_FALSE(FileOf(Import(Write("normal.stl", BinaryStl(*MakeBox({20, 20, 20}))))).NeedsUnit());
  // Too large to store.
  EXPECT_NEAR(PlaceImported(file, 1e60).WorldBounds().value_or(Bounds{}).size().x, 0.02, 1e-6);
}

TEST_F(ImportTest, TurnsTheChosenDirectionUp) {
  for (const auto& [up, direction] : std::vector<std::pair<Up, Vec3d>>{{Up::kX, {1, 0, 0}},
                                                                       {Up::kY, {0, 1, 0}},
                                                                       {Up::kZ, {0, 0, 1}},
                                                                       {Up::kMinusX, {-1, 0, 0}},
                                                                       {Up::kMinusY, {0, -1, 0}},
                                                                       {Up::kMinusZ, {0, 0, -1}}}) {
    const Matrix4 turn = TurnUp(up);
    EXPECT_LT(Length(turn.TransformPoint(direction) - Vec3d{0, 0, 1}), 1e-12);
    // It only turns, and doesn't mirror.
    const Vec3d x = turn.TransformPoint({1, 0, 0});
    const Vec3d y = turn.TransformPoint({0, 1, 0});
    EXPECT_LT(Length(Cross(x, y) - turn.TransformPoint({0, 0, 1})), 1e-12);
  }
  const ImportedFile file = FileOf(Import(Write("box.stl", BinaryStl(*MakeBox({10, 20, 30})))));
  const Bounds bounds = PlaceImported(file, 1, Up::kY).WorldBounds().value_or(Bounds{});
  EXPECT_LT(Length(bounds.size() - Vec3d{10, 30, 20}), 1e-4);
  EXPECT_NEAR(bounds.minimum.z, 0, 1e-4);
}

}  // namespace
}  // namespace mulciber

int main(int argc, char** argv) {
  const QCoreApplication app(argc, argv);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
