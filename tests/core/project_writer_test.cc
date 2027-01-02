#include "core/io/project_writer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/dimensions.h"
#include "core/geometry/primitives.h"
#include "core/io/package.h"
#include "core/io/primitive_records.h"
#include "core/io/project_changes.h"
#include "core/io/project_reader.h"
#include "core/io/replacement_file.h"

#ifdef __linux__
#include <sys/resource.h>

#include <csignal>
#endif

namespace mulciber {
namespace {

namespace fs = std::filesystem;

class ProjectWriterTest : public testing::Test {
 protected:
  void SetUp() override {
    folder_ =
        fs::path(testing::TempDir()) /
        ("writer_" + std::string(testing::UnitTest::GetInstance()->current_test_info()->name()));
    fs::remove_all(folder_);
    fs::create_directories(folder_);
  }
  void TearDown() override { fs::remove_all(folder_); }

  fs::path WriteFile(const std::string& name, const std::string& contents) const {
    fs::path path = folder_ / name;
    std::ofstream(path, std::ios::binary) << contents;
    return path;
  }

  static std::string ReadFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
  }

  std::size_t FileCount() const {
    return static_cast<std::size_t>(
        std::distance(fs::directory_iterator(folder_), fs::directory_iterator()));
  }

  const fs::path& folder() const { return folder_; }

 private:
  fs::path folder_;
};

Part MakePart(const std::string& name, MeshPtr mesh) {
  Part part;
  part.name = name;
  part.mesh = std::move(mesh);
  return part;
}

// What came from a file also has data about it.
void ExpectSamePlaces(const std::vector<Instance>& actual, const std::vector<Instance>& expected) {
  EXPECT_TRUE(std::ranges::equal(actual, expected, [](const Instance& a, const Instance& b) {
    return a.plate == b.plate && a.transform == b.transform;
  }));
}

FileStamp MustStamp(const fs::path& path) {
  const auto stamp = FileStamp::Of(path);
  EXPECT_TRUE(stamp.has_value());
  return stamp.value_or(FileStamp{});
}

Scene BoxScene() {
  Scene scene;
  scene.objects.push_back({ObjectId{1}, "Box", {MakePart("Box", MakeBox({20, 20, 20}))}, {{}}});
  return scene;
}

LoadedProject MustLoad(const fs::path& path) {
  LoadProgress progress;
  auto result = LoadProject(path, progress);
  if (const auto* error = std::get_if<LoadError>(&result)) {
    ADD_FAILURE() << "error " << static_cast<int>(error->kind) << " " << error->detail;
    return {};
  }
  return std::get<LoadedProject>(std::move(result));
}

TEST_F(ProjectWriterTest, ReadingGivesBackExactlyWhatWasWritten) {
  Scene scene = BoxScene();
  // Numbers that need every digit, and a name that needs escaping.
  Matrix4 turned = Matrix4::Translation({1.0 / 3, -std::numbers::pi, 1e-9});
  turned.at(0, 0) = 0.1;
  turned.at(0, 1) = -1.0 / 7;
  Part tilted = MakePart("a \"<b>\" & 'c' 模型", MakeSphere(7.3F, 12, 7));
  tilted.transform = turned;
  scene.objects.push_back({ObjectId{2},
                           "Two parts",
                           {tilted, MakePart("Plain", MakeBox({1, 2, 3}))},
                           {{0, turned}, {0, Matrix4::Translation({50, 0, 0})}}});
  // One part that is named differently from its object.
  scene.objects.push_back({ObjectId{3}, "Outer", {MakePart("Inner", MakeBox({1, 1, 1}))}, {{}}});

  const fs::path path = folder() / fs::path(u8"é 模型.3mf");
  ASSERT_FALSE(WriteProject(scene, path, "1.2.3"));

  const LoadedProject loaded = MustLoad(path);
  EXPECT_TRUE(loaded.is_own_project);
  EXPECT_FALSE(loaded.is_bambu_project);
  EXPECT_EQ(loaded.stamp, FileStamp::Of(path));
  ASSERT_EQ(loaded.scene.objects.size(), scene.objects.size());
  for (std::size_t i = 0; i < scene.objects.size(); ++i) {
    const Object& expected = scene.objects[i];
    const Object& actual = loaded.scene.objects[i];
    EXPECT_EQ(actual.name, expected.name);
    ExpectSamePlaces(actual.instances, expected.instances);
    ASSERT_EQ(actual.parts.size(), expected.parts.size());
    for (std::size_t j = 0; j < expected.parts.size(); ++j) {
      EXPECT_EQ(actual.parts[j].name, expected.parts[j].name);
      EXPECT_EQ(actual.parts[j].transform, expected.parts[j].transform);
      const Mesh& mesh = *expected.parts[j].mesh;
      const Mesh& read = *actual.parts[j].mesh;
      EXPECT_TRUE(std::ranges::equal(read.vertices(), mesh.vertices()));
      EXPECT_TRUE(std::ranges::equal(read.triangles(), mesh.triangles()));
    }
  }
}

// The mesh stays as it is, and the mirroring is in the transform (TR5).
TEST_F(ProjectWriterTest, KeepsMirroredAndTurnedObjects) {
  Scene scene = BoxScene();
  const Selection all = {{ObjectId{1}, 0}};
  scene = Transformed(scene, all, ScalingAround({-1, 1, 1}, {30, 0, 0})).value_or(Scene{});
  scene = Transformed(scene, all, RotationAround(Axis::kZ, 33, {5, 6, 0})).value_or(Scene{});
  ASSERT_EQ(scene.objects.size(), 1U);
  const fs::path path = folder() / "mirrored.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.0").has_value());
  const LoadedProject loaded = MustLoad(path);
  ASSERT_EQ(loaded.scene.objects.size(), 1U);
  ExpectSamePlaces(loaded.scene.objects.at(0).instances, scene.objects.at(0).instances);
}

TEST_F(ProjectWriterTest, PrimitivesStayPrimitives) {
  const auto part_for = [](PrimitiveShape shape) {
    const Primitive primitive = DefaultPrimitive(shape);
    Part part = MakePart("Shape", MakePrimitive(primitive));
    part.primitive = primitive;
    return part;
  };
  Scene scene = BoxScene();
  scene.objects.push_back({ObjectId{2},
                           "Two parts",
                           {part_for(PrimitiveShape::kTorus), part_for(PrimitiveShape::kTube)},
                           {{}}});
  Part colored = part_for(PrimitiveShape::kCone);
  colored.color = Color{1, 2, 3, 255};
  scene.objects.push_back({ObjectId{3}, "Shape", {colored}, {{}, {}}});

  const fs::path path = folder() / "a.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.2.3"));
  const LoadedProject project = MustLoad(path);
  EXPECT_TRUE(project.is_own_project);
  ASSERT_EQ(project.scene.objects.size(), scene.objects.size());
  for (std::size_t i = 0; i < scene.objects.size(); ++i) {
    const std::vector<Part>& parts = project.scene.objects[i].parts;
    ASSERT_EQ(parts.size(), scene.objects[i].parts.size());
    for (std::size_t j = 0; j < parts.size(); ++j) {
      EXPECT_EQ(parts[j].primitive, scene.objects[i].parts[j].primitive);
    }
  }
}

TEST_F(ProjectWriterTest, TextStaysText) {
  TextShape text{.text = "I", .font = "Any", .use = TextUse::kCut};
  text.glyphs = {{{{0, 0}, {{.end = {0.2, 0}}, {.end = {0.2, 1}}, {.end = {0, 1}}}}}};
  text.lines = {{{{0, 0, {0, 0}}}, 1, 0.2}};
  Scene scene = BoxScene();
  Part& part = scene.objects[0].parts.emplace_back();
  part.name = "I";
  part.role = PartRole::kNegative;
  part.mesh = MakeText(text);
  part.text = std::make_shared<const TextShape>(text);
  ASSERT_TRUE(part.mesh);
  const fs::path path = folder() / "text.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.2.3"));
  const LoadedProject project = MustLoad(path);
  const std::vector<Part>& parts = project.scene.objects.at(0).parts;
  ASSERT_EQ(parts.size(), 2U);
  EXPECT_FALSE(parts[0].text);
  ASSERT_TRUE(parts[1].text);
  EXPECT_EQ(*parts[1].text, text);
}

TEST_F(ProjectWriterTest, AMeshThatAnotherProgramChangedIsNoPrimitive) {
  Scene scene = BoxScene();
  scene.objects[0].parts[0].primitive = Primitive{};
  const fs::path path = folder() / "a.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.2.3"));
  EXPECT_EQ(MustLoad(path).scene.objects.at(0).parts.at(0).primitive, Primitive{});

  auto opened = Package::Open(path);
  ASSERT_TRUE(std::holds_alternative<Package>(opened));
  auto& package = std::get<Package>(opened);
  std::string model = package.Read("3D/3dmodel.model").value_or("");
  const std::size_t place = model.find("x=\"10\"");
  ASSERT_NE(place, std::string::npos);
  model.replace(place, 6, "x=\"11\"");
  const fs::path changed = folder() / "b.3mf";
  ASSERT_FALSE(package.WriteCopy(changed, {{"3D/3dmodel.model", model}}));
  EXPECT_FALSE(MustLoad(changed).scene.objects.at(0).parts.at(0).primitive);
}

TEST_F(ProjectWriterTest, TellsWhatAPlainFileCannotHave) {
  EXPECT_TRUE(NotesFor(BoxScene(), {}, nullptr).empty());
  Scene scene = BoxScene();
  scene.filaments = {{1, 2, 3, 255}};
  Part hole = scene.objects.at(0).parts.at(0);
  hole.role = PartRole::kNegative;
  scene.objects.at(0).parts.at(0).filament = 0;
  scene.objects.at(0).parts.push_back(hole);
  const std::vector<SaveNote> notes = NotesFor(scene, {}, nullptr);
  ASSERT_EQ(notes.size(), 2U);
  EXPECT_EQ(notes[0].kind, SaveNote::Kind::kUncutParts);
  EXPECT_EQ(notes[0].object, scene.objects.at(0).name);
  EXPECT_EQ(notes[1].kind, SaveNote::Kind::kFilaments);
  EXPECT_TRUE(NotesFor(scene, scene, nullptr).empty());

  const fs::path path = folder() / "plain.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.0"));
  const LoadedProject project = MustLoad(path);
  EXPECT_EQ(project.scene.objects.at(0).parts.at(0).color, (Color{1, 2, 3, 255}));
}

TEST_F(ProjectWriterTest, KeepsDimensionsWhileTheirPlaceIsThere) {
  Scene scene;
  // Numbers in the file differ from places in the list, since a hole has its own.
  Part hole = MakePart("Hole", MakeBox({2, 2, 2}));
  hole.role = PartRole::kNegative;
  const Matrix4 away = Matrix4::Translation({40, 0, 0});
  scene.objects.push_back({ObjectId{5}, "A", {MakePart("A", MakeBox({10, 10, 10})), hole}, {{}}});
  scene.objects.push_back(
      {ObjectId{3}, "B", {MakePart("B", MakeBox({4, 4, 4}))}, {{0, away * away}, {0, away}}});
  scene.dimensions = {{Dimension::Kind::kBetweenPlanes,
                       {MakeDimensionEnd(scene, {ObjectId{5}, 0}, {5, 0, 1}, {1, 0, 0}),
                        MakeDimensionEnd(scene, {ObjectId{3}, 1}, {38, 1, 3}, {-1, 0, 0})}}};
  const fs::path path = folder() / "a.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.2.3"));
  Document document;
  document.Reset(MustLoad(path).scene);
  const Scene& read = *document.scene();
  ASSERT_EQ(read.dimensions.size(), 1U);
  EXPECT_EQ(read.dimensions[0].ends[1].copy, (InstanceId{read.objects[1].id, 1}));
  const auto line = LineOf(read, read.dimensions[0]);
  ASSERT_TRUE(line);
  EXPECT_NEAR(line->Length(), 33, 1e-5);

  // As if another program had changed a mesh.
  scene.dimensions[0].ends[0].on_surface.x += 1;
  ASSERT_FALSE(WriteProject(scene, path, "1.2.3"));
  EXPECT_TRUE(MustLoad(path).scene.dimensions.empty());
}

TEST_F(ProjectWriterTest, KeepsPlatesAndTheirSize) {
  Scene scene = BoxScene();
  scene.bed = {.width_mm = 180, .depth_mm = 180, .height_mm = 170, .is_round = true};
  scene.bed.blocked = {{{1, 2, 0}, {30, 40, 0}}};
  scene.plates = {{"first"}, {}, {"数"}};
  scene.objects.at(0).instances.at(0).plate = 2;
  const fs::path path = folder() / "plates.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.0"));
  const Scene read = MustLoad(path).scene;
  EXPECT_EQ(read.bed, scene.bed);
  ASSERT_EQ(read.plates.size(), 3U);
  for (std::size_t i = 0; i < 3; ++i) {
    EXPECT_EQ(read.plates[i].name, scene.plates[i].name);
  }
  EXPECT_EQ(read.objects.at(0).instances.at(0).plate, 2U);
}

TEST_F(ProjectWriterTest, KeepsHolesWhereOtherProgramsDoNotPrintThem) {
  Scene scene = BoxScene();
  Object& object = scene.objects.at(0);
  const Primitive cylinder = DefaultPrimitive(PrimitiveShape::kCylinder);
  Part hole;
  hole.name = "Hole & more";
  hole.role = PartRole::kNegative;
  hole.mesh = MakePrimitive(cylinder);
  hole.primitive = cylinder;
  hole.transform = Matrix4::Translation({1.0 / 3, 2, -1});
  Part modifier = hole;
  modifier.role = PartRole::kModifier;
  object.parts.push_back(hole);
  object.parts.insert(object.parts.begin(), modifier);

  const fs::path path = folder() / "hole.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.0"));
  const Object read = MustLoad(path).scene.objects.at(0);
  ASSERT_EQ(read.parts.size(), object.parts.size());
  EXPECT_EQ(read.parts.front().role, PartRole::kModifier);
  EXPECT_EQ(read.parts.back().role, PartRole::kNegative);
  EXPECT_EQ(read.parts.back().name, "Hole & more");
  EXPECT_EQ(read.parts.back().primitive, cylinder);
  EXPECT_EQ(read.parts.back().transform, hole.transform);
  EXPECT_EQ(HashOf(*read.parts.back().mesh), HashOf(*hole.mesh));

  // Another program that knows nothing about them has only what is printed.
  auto opened = Package::Open(path);
  ASSERT_TRUE(std::holds_alternative<Package>(opened));
  const fs::path other = folder() / "other.3mf";
  ASSERT_FALSE(std::get<Package>(opened).WriteCopy(other, {{"Metadata/mulciber.json", "{}"}}));
  EXPECT_EQ(MustLoad(other).scene.objects.at(0).parts.size(), object.parts.size() - 2);
}

TEST_F(ProjectWriterTest, KeepsColors) {
  const Color red{255, 0, 0, 255};
  const Color half_blue{0, 1, 0xAB, 128};
  auto surface = std::make_shared<SurfaceColors>();
  surface->corners = {{1, {red, half_blue, red}}, {11, {half_blue, half_blue, half_blue}}};
  Scene scene;
  Object object;
  object.name = "Colored";
  object.instances = {{}};
  for (int i = 0; i < 4; ++i) {
    Part part;
    part.name = "Part " + std::to_string(i);
    part.mesh = MakeBox({1, 2, 3});
    if (i % 2 == 1) {
      part.color = half_blue;
    }
    if (i >= 2) {
      part.surface = surface;
    }
    object.parts.push_back(part);
  }
  scene.objects = {object};
  const fs::path path = folder() / "colors.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.0"));

  const LoadedProject project = MustLoad(path);
  EXPECT_TRUE(project.is_own_project);
  ASSERT_EQ(project.scene.objects.size(), 1U);
  const std::vector<Part>& parts = project.scene.objects[0].parts;
  ASSERT_EQ(parts.size(), object.parts.size());
  for (std::size_t i = 0; i < parts.size(); ++i) {
    EXPECT_EQ(parts[i].color, object.parts[i].color);
    ASSERT_EQ(parts[i].surface != nullptr, i >= 2);
    if (parts[i].surface) {
      ASSERT_EQ(parts[i].surface->corners.size(), 2U);
      for (std::size_t j = 0; j < 2; ++j) {
        EXPECT_EQ(parts[i].surface->corners[j].triangle, surface->corners[j].triangle);
        EXPECT_EQ(parts[i].surface->corners[j].colors, surface->corners[j].colors);
      }
    }
  }
}

TEST_F(ProjectWriterTest, OnlyItsOwnFilesCanBeWrittenAgain) {
  const std::vector<std::string> parts = {"[Content_Types].xml", "_rels/.rels", "3D/3dmodel.model"};
  EXPECT_TRUE(IsOwnProject("Mulciber-0.1.0", parts));
  EXPECT_FALSE(IsOwnProject("BambuStudio-02.07.00.00", parts));
  EXPECT_FALSE(IsOwnProject("", parts));
  std::vector<std::string> more = parts;
  more.emplace_back("Metadata/mulciber.json");
  EXPECT_TRUE(IsOwnProject("Mulciber-0.1.0", more));
  more.emplace_back("Metadata/thumbnail.png");
  EXPECT_FALSE(IsOwnProject("Mulciber-0.1.0", more));
}

TEST_F(ProjectWriterTest, ACopyIsTheSameByteForByte) {
  const std::string contents("any\0bytes\r\n", 11);
  const fs::path original = WriteFile("a.3mf", contents);
  fs::permissions(original, fs::perms::owner_read);
  const fs::path copy = folder() / "b.3mf";
  ASSERT_FALSE(CopyProject(original, MustStamp(original), copy));
  EXPECT_EQ(ReadFile(copy), contents);
  EXPECT_NE(fs::status(copy).permissions() & fs::perms::owner_write, fs::perms::none);
  EXPECT_EQ(FileCount(), 2U);
  // Windows can't remove it otherwise.
  fs::permissions(original, fs::perms::owner_all);
}

TEST_F(ProjectWriterTest, DoesNotCopyAFileThatWasChangedSinceItWasRead) {
  const fs::path original = WriteFile("a.3mf", "old");
  const FileStamp stamp = MustStamp(original);
  const fs::path copy = WriteFile("b.3mf", "precious");
  WriteFile("a.3mf", "newer");
  EXPECT_EQ(CopyProject(original, stamp, copy), SaveError::kOriginalChanged);
  fs::remove(original);
  EXPECT_EQ(CopyProject(original, stamp, copy), SaveError::kOriginalChanged);
  EXPECT_EQ(ReadFile(copy), "precious");
  EXPECT_EQ(FileCount(), 1U);
}

TEST_F(ProjectWriterTest, AFailureLeavesTheOldFileAndNothingElse) {
  // A folder can't be replaced with a file, and there is no folder for the other one.
  fs::create_directory(folder() / "folder.3mf");
  WriteFile("folder.3mf/inside", "precious");
  EXPECT_EQ(WriteProject(BoxScene(), folder() / "folder.3mf", "1"), SaveError::kCannotWrite);
  EXPECT_EQ(WriteProject(BoxScene(), folder() / "missing" / "a.3mf", "1"), SaveError::kCannotWrite);
  EXPECT_EQ(ReadFile(folder() / "folder.3mf" / "inside"), "precious");
  EXPECT_EQ(FileCount(), 1U);
}

#ifdef _WIN32
TEST_F(ProjectWriterTest, AFileThatAnotherProgramHasOpenStaysAsItIs) {
  const fs::path path = WriteFile("a.3mf", "precious");
  {
    const std::ifstream other_program(path);
    EXPECT_EQ(WriteProject(BoxScene(), path, "1"), SaveError::kCannotWrite);
  }
  EXPECT_EQ(ReadFile(path), "precious");
  EXPECT_EQ(FileCount(), 1U);
}
#endif

#ifdef __linux__
TEST_F(ProjectWriterTest, AFullDiskLeavesTheOldFileAsItIs) {
  const fs::path path = WriteFile("a.3mf", "precious");
  const fs::path original = WriteFile("b.3mf", std::string(100'000, 'x'));
  Scene scene = BoxScene();
  scene.objects[0].parts[0].mesh = MakeSphere(10, 100, 50);

  // A limit on the size of files fails in the same place as a full disk.
  rlimit old_limit{};
  ASSERT_EQ(getrlimit(RLIMIT_FSIZE, &old_limit), 0);
  const auto old_handler = std::signal(SIGXFSZ, SIG_IGN);
  const rlimit limit{4096, old_limit.rlim_max};
  ASSERT_EQ(setrlimit(RLIMIT_FSIZE, &limit), 0);
  const auto written = WriteProject(scene, path, "1");
  const auto copied = CopyProject(original, MustStamp(original), path);
  setrlimit(RLIMIT_FSIZE, &old_limit);
  std::signal(SIGXFSZ, old_handler);

  EXPECT_EQ(written, SaveError::kCannotWrite);
  EXPECT_EQ(copied, SaveError::kCannotWrite);
  EXPECT_EQ(ReadFile(path), "precious");
  EXPECT_EQ(FileCount(), 2U);
}
#endif

TEST_F(ProjectWriterTest, ReplacingKeepsPermissionsLinksAndUnrelatedFiles) {
  const fs::path path = WriteFile("a.3mf", "old");
  WriteFile("a.3mf.tmp", "someone else's");
  const fs::perms permissions = fs::perms::owner_read | fs::perms::owner_write;
  fs::permissions(path, permissions);
  const fs::perms before = fs::status(path).permissions();
  fs::path link = folder() / "link.3mf";
  std::error_code no_links;  // Windows needs a special right to make one.
  fs::create_symlink(path, link, no_links);
  if (no_links) {
    link = path;
  }

  ReplacementFile file(link);
  std::ofstream(file.path()) << "new";
  ASSERT_TRUE(file.Commit());
  EXPECT_EQ(ReadFile(path), "new");
  EXPECT_EQ(fs::status(path).permissions(), before);
  EXPECT_EQ(fs::is_symlink(link), !no_links);
  EXPECT_EQ(ReadFile(folder() / "a.3mf.tmp"), "someone else's");
}

}  // namespace
}  // namespace mulciber
