// Plugins that are written in Python, in the Python that comes with the app.

#include <gtest/gtest.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <variant>

#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/io/package.h"
#include "plugins/export_file.h"
#include "plugins/import_fixture.h"
#include "plugins/plugin_package.h"

namespace mulciber {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

std::string Contents(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

class PythonPluginTest : public ImportTest {
 protected:
  PythonPluginTest() {
    constexpr auto kAll = fs::copy_options::recursive;
    fs::copy(Utf8Path(EXAMPLE_DIR) / "python" / "height_map", places_.included / "height_map",
             kAll);
    fs::copy(Utf8Path(PYTHON_PLUGIN_DIR) / "bad_python", places_.included / "bad_python", kAll);
    plugins_ = PluginList(places_);
  }

  Result MisbehaveInPython(std::string_view action, const ImportOptions& options = {}) {
    return Import(Write("file.badpy", "bad " + std::string(action)), options);
  }

  // The kind of the error, and what the user is told about it.
  std::pair<Kind, std::string> Failure(std::string_view action, const ImportOptions& options = {}) {
    const Result result = MisbehaveInPython(action, options);
    const auto* const error = std::get_if<LoadError>(&result);
    if (error == nullptr) {
      ADD_FAILURE() << "it was imported: " << action;
      return {};
    }
    return {error->kind, error->detail};
  }

  std::variant<ExportReport, ExportError> Export(std::string_view name) {
    Part part;
    part.name = "Part é";
    part.mesh = MakeBox({10, 20, 30});
    part.color = Color{1, 2, 3, 255};
    Scene scene;
    scene.objects.resize(2);
    int id = 0;
    for (Object& object : scene.objects) {
      object.id = ObjectId{static_cast<std::uint64_t>(++id)};
      object.name = "Object " + std::to_string(id);
      object.parts = {part};
      object.instances.push_back(
          {.plate = 0, .transform = Matrix4::Translation({id * 100.0, 0, 0})});
    }
    const fs::path path = Write("other.txt", "x").parent_path() / Utf8Path(name);
    return ExportFile(plugins_, scene, {}, path, progress_);
  }
};

TEST_F(PythonPluginTest, ReadsWhatItSays) {
  const ImportedFile file = FileOf(MisbehaveInPython("everything"));
  EXPECT_EQ(file.millimeters_per_unit, 25.4);
  ASSERT_EQ(file.scene.objects.size(), 1U);
  const Object& object = file.scene.objects[0];
  EXPECT_EQ(object.name, "Object é");
  ASSERT_EQ(object.instances.size(), 3U);
  EXPECT_EQ(object.instances[2].transform.at(0, 3), 100);
  ASSERT_EQ(object.parts.size(), 1U);
  const Part& part = object.parts[0];
  EXPECT_EQ(part.name, "Part é");
  EXPECT_EQ(part.color, (Color{1, 2, 3, 255}));
  EXPECT_EQ(part.mesh->triangles().size(), 4U);
  EXPECT_TRUE(CheckMesh(*part.mesh).is_solid());
  ASSERT_NE(part.surface, nullptr);
  ASSERT_EQ(part.surface->corners.size(), 4U);
  EXPECT_EQ(part.surface->corners[3].colors[2], (Color{33, 34, 35, 255}));
}

TEST_F(PythonPluginTest, SaysWhatWentWrongAndWhere) {
  using Expected = std::pair<Kind, std::string>;
  const auto [kind, text] = Failure("raise");
  EXPECT_EQ(kind, Kind::kImportFailed);
  EXPECT_TRUE(text.starts_with("ValueError: twelve is  too much (__init__.py, line ")) << text;
  // In the plugin, and not in NumPy.
  const auto [deep_kind, deep_text] = Failure("raise deep");
  EXPECT_EQ(deep_kind, Kind::kImportFailed);
  EXPECT_TRUE(deep_text.find("(__init__.py, line ") != std::string::npos) << deep_text;
  EXPECT_EQ(Failure("unsupported"), Expected(Kind::kImportFailed, "It is from the future."));
  EXPECT_EQ(Failure("cannot read").first, Kind::kCannotOpen);
  EXPECT_EQ(Failure("out of memory").first, Kind::kOutOfMemory);
  for (const char* const action :
       {"missing vertex", "negative vertex", "flat list", "fractions", "late up", "exit"}) {
    EXPECT_EQ(Failure(action).first, Kind::kImportFailed) << action;
  }
}

TEST_F(PythonPluginTest, CanNotHarmTheApp) {
  EXPECT_EQ(Failure("crash"), std::pair(Kind::kPluginCrashed, std::string("Bad Python")));
  EXPECT_EQ(Failure("bad pointer").first, Kind::kPluginCrashed);
  EXPECT_EQ(Failure("grow", {.memory_limit = std::uint64_t{400} << 20}).first, Kind::kOutOfMemory);
  // Neither of these may keep the app waiting.
  const auto start = Clock::now();
  FileOf(MisbehaveInPython("leave a thread"));
  EXPECT_TRUE(FileOf(MisbehaveInPython("print")).warnings.empty());
  EXPECT_LT(Clock::now() - start, std::chrono::seconds(20));
}

TEST_F(PythonPluginTest, CanBeCanceled) {
  for (const char* const action : {"hang", "hang without letting go", "wait politely"}) {
    progress_.canceled = false;
    std::thread cancel([this] {
      std::this_thread::sleep_for(std::chrono::milliseconds(700));
      progress_.canceled = true;
    });
    const auto start = Clock::now();
    EXPECT_EQ(Failure(action).first, Kind::kCanceled) << action;
    EXPECT_LT(Clock::now() - start, std::chrono::seconds(10)) << action;
    cancel.join();
  }
}

TEST_F(PythonPluginTest, ReadsOnlyNeighborsInsideTheFolder) {
  Write("neighbor é.txt", "hello é");
  const ImportedFile file = FileOf(MisbehaveInPython("neighbor"));
  ASSERT_EQ(file.warnings.size(), 5U);
  EXPECT_EQ(file.warnings[0], "hello é");
  for (std::size_t i = 1; i < file.warnings.size(); ++i) {
    EXPECT_TRUE(file.warnings[i].ends_with("can't be read.")) << file.warnings[i];
  }
}

TEST_F(PythonPluginTest, UsesOnlyThePythonOfTheApp) {
  // The variables can't have every name on Windows, so this isn't in the folder of the other files.
  const fs::path own = folder_ / "other python";
  fs::create_directories(own);
  std::ofstream(own / "json.py") << "raise SystemError('the wrong one')";
  const QByteArray folder = QString::fromStdU16String(own.u16string()).toLocal8Bit();
  ASSERT_TRUE(qputenv("PYTHONPATH", folder) && qputenv("PYTHONHOME", folder));
  const ImportedFile file = FileOf(MisbehaveInPython("environment"));
  qunsetenv("PYTHONPATH");
  qunsetenv("PYTHONHOME");
  ASSERT_EQ(file.warnings.size(), 1U);
  const QJsonObject facts =
      QJsonDocument::fromJson(QByteArray::fromStdString(file.warnings[0])).object();
  EXPECT_EQ(facts["flags"].toArray(), (QJsonArray{1, 1}));
  EXPECT_TRUE(facts["bytecode"].toBool());
  const fs::path app_python = fs::canonical(Utf8Path(PYTHON_DIR));
  const QJsonArray paths = facts["path"].toArray();
  ASSERT_FALSE(paths.isEmpty());
  // Only the last one is that of the plugin.
  for (qsizetype i = 0; i < paths.size(); ++i) {
    const fs::path path = fs::weakly_canonical(paths[i].toString().toStdU16String());
    EXPECT_EQ(path.u16string().starts_with(app_python.u16string()), i + 1 < paths.size()) << path;
  }
  // It wrote nothing beside the plugin.
  EXPECT_FALSE(fs::exists(places_.included / "bad_python/python/bad_python/__pycache__"));
}

TEST_F(PythonPluginTest, WritesWhatItGets) {
  const auto result = Export("out.badpy");
  ASSERT_TRUE(std::holds_alternative<ExportReport>(result));
  const fs::path folder = Write("other.txt", "x").parent_path();
  const std::string data = Contents(folder / "out.badpy");
  EXPECT_EQ(data, std::string(28, '\0') + std::string("\0\2\3\5", 4));
  const QJsonArray objects =
      QJsonDocument::fromJson(QByteArray::fromStdString(Contents(folder / "out.txt"))).array();
  ASSERT_EQ(objects.size(), 2);
  EXPECT_EQ(objects[1]["name"].toString(), "Object 2");
  const QJsonArray part = objects[1]["parts"].toArray().at(0).toArray();
  EXPECT_EQ(part[0].toString(), "Part é");
  EXPECT_EQ(part[1].toArray().size(), 8);
  EXPECT_GT(part[1].toArray().at(0).toArray().at(0).toDouble(), 190);
  EXPECT_EQ(part[2].toArray().size(), 12);
  EXPECT_EQ(part[3].toArray(), (QJsonArray{1, 2, 3, 255}));
  EXPECT_TRUE(part[4].isNull());
}

TEST_F(PythonPluginTest, AFailedExportLeavesNoFile) {
  using ErrorKind = ExportError::Kind;
  for (const auto& [name, kind] : {std::pair{"raise.badpy", ErrorKind::kFailed},
                                   std::pair{"crash.badpy", ErrorKind::kPluginCrashed}}) {
    const auto result = Export(name);
    const auto* const error = std::get_if<ExportError>(&result);
    ASSERT_NE(error, nullptr) << name;
    EXPECT_EQ(error->kind, kind) << name << error->detail;
    EXPECT_FALSE(fs::exists(Write("other.txt", "x").parent_path() / name));
  }
}

TEST_F(PythonPluginTest, TheExampleWorks) {
  const ImportedFile terrain = FileOf(
      Import(Write("Berg ü.asc",
                   "ncols 3\nnrows 2\nxllcorner 0\nyllcorner 0\ncellsize 30\nNODATA_value -9999\n"
                   "10 20 -9999\n10 10 40\n")));
  ASSERT_EQ(terrain.scene.objects.size(), 1U);
  EXPECT_EQ(terrain.scene.objects[0].name, "Berg ü");
  const Mesh& mesh = *terrain.scene.objects[0].parts.at(0).mesh;
  EXPECT_TRUE(CheckMesh(mesh).is_solid());
  const Vec3d size = terrain.scene.WorldBounds()->size();
  EXPECT_NEAR(size.x, 150, 1e-3);
  EXPECT_NEAR(size.y, 75, 1e-3);
  EXPECT_NEAR(size.z, 2 + 75, 1e-3);

  const Result damaged = Import(Write("short.asc", "ncols 3\nnrows 2\ncellsize 30\n1 2 3\n"));
  ASSERT_TRUE(std::holds_alternative<LoadError>(damaged));
  EXPECT_EQ(std::get<LoadError>(damaged).detail, "The file has 3 heights, and not 2 rows of 3.");

  ASSERT_TRUE(std::holds_alternative<ExportReport>(Export("boxes.off")));
  // Another plugin reads it.
  const ImportedFile boxes = FileOf(Import(Write("other.txt", "x").parent_path() / "boxes.off"));
  EXPECT_NEAR(boxes.scene.WorldBounds()->size().x, 110, 1e-3);
}

TEST_F(PythonPluginTest, APackageCanBeInstalled) {
  const std::string manifest = Contents(Utf8Path(EXAMPLE_DIR) / "python/height_map/plugin.json");
  const fs::path code = Utf8Path(EXAMPLE_DIR) / "python/height_map/python/height_map/__init__.py";
  places_.installed = folder_ / "installed é";
  fs::remove_all(places_.included / "height_map");
  const fs::path package = folder_ / "a.mulciberplugin";
  const std::string entry = "\"entry\": \"height_map\"";
  const auto with_entry = [&](const std::string& name) {
    std::string text = manifest;
    return text.replace(text.find(entry), entry.size(), "\"entry\": \"" + name + "\"");
  };
  ASSERT_FALSE(Package::Create(package, {{"plugin.json", with_entry("other")}}).has_value());
  auto unpacked = UnpackedPlugin::Unpack(package, places_);
  ASSERT_TRUE(std::holds_alternative<PluginPackageError>(unpacked));
  EXPECT_EQ(std::get<PluginPackageError>(unpacked), PluginPackageError::kNotAPlugin);

  // The last one would hide a module of Python itself.
  for (const std::string name : {"height_map", "json"}) {
    ASSERT_FALSE(Package::Create(package, {{"plugin.json", with_entry(name)},
                                           {"python/" + name + "/__init__.py", Contents(code)}})
                     .has_value());
    unpacked = UnpackedPlugin::Unpack(package, places_);
    ASSERT_TRUE(std::holds_alternative<UnpackedPlugin>(unpacked));
    EXPECT_TRUE(std::get<UnpackedPlugin>(unpacked).Install());
    plugins_ = PluginList(places_);
    const Result result = Import(Write("a.asc", "ncols 2\nnrows 2\ncellsize 1\n1 2\n3 4\n"));
    if (name == "json") {
      ASSERT_TRUE(std::holds_alternative<LoadError>(result));
      EXPECT_EQ(std::get<LoadError>(result).detail,
                "ImportError: Python has a module with the name json");
    } else {
      FileOf(result);
    }
  }
}

}  // namespace
}  // namespace mulciber
