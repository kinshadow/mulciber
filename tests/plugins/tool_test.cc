// Tools of plugins, native ones and those in Python.

#include <gtest/gtest.h>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/coloring.h"
#include "core/geometry/boolean.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "plugins/import_fixture.h"
#include "plugins/run_tool.h"

namespace mulciber {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Json = QJsonObject;

constexpr const char* kNative = "io.github.kinshadow.bad";
constexpr const char* kPython = "io.github.kinshadow.bad-python";
constexpr const char* kExample = "io.github.kinshadow.example.hole-grid";
constexpr ObjectId kObject{7};
constexpr ObjectId kFirstNew{1000};

Json ToJson(const std::string& text) {
  return QJsonDocument::fromJson(QByteArray::fromStdString(text)).object();
}

double VolumeOf(const Part& part) { return SolidVolume(*part.mesh).value_or(-1); }

// A build with the sanitizer has no geometry for Python.
constexpr bool kHasSolids = HAS_PYTHON_SOLIDS != 0;

class ToolTest : public ImportTest {
 protected:
  ToolTest() {
    constexpr auto kAll = fs::copy_options::recursive;
    fs::copy(Utf8Path(EXAMPLE_DIR) / "python/hole_grid", places_.included / "hole_grid", kAll);
    fs::copy(Utf8Path(PYTHON_PLUGIN_DIR) / "bad_python", places_.included / "bad_python", kAll);
    plugins_ = PluginList(places_);

    scene_.filaments = {Color{255, 0, 0, 255}, Color{0, 255, 0, 255}};
    scene_.plates.resize(2);
    Object& object = scene_.objects.emplace_back();
    object.id = kObject;
    object.name = "Object é";
    Part part;
    part.name = "Body";
    part.mesh = MakeBox({20, 20, 10});
    part.filament = 1;
    part.primitive = DefaultPrimitive(PrimitiveShape::kBox);
    object.parts.push_back(part);
    part.name = "Helper";
    part.role = PartRole::kModifier;
    part.filament.reset();
    part.transform = Matrix4::Translation({0, 0, 10});
    object.parts.push_back(part);
    // Twice as large on the second plate, and mirrored.
    Matrix4 mirrored = Matrix4::Translation({100, 100, 0});
    mirrored.at(0, 0) = -2;
    mirrored.at(1, 1) = 2;
    mirrored.at(2, 2) = 2;
    object.instances = {{.plate = 0, .transform = Matrix4::Translation({50, 60, 0})},
                        {.plate = 1, .transform = mirrored}};
    Object& other = scene_.objects.emplace_back(object);
    other.id = ObjectId{8};
  }

  std::variant<ToolResult, LoadError> Run(const char* plugin, std::string_view tool,
                                          ToolValues values = {}, std::size_t copy = 0) {
    ToolRequest request{.plugin = plugin,
                        .tool = std::string(tool),
                        .values = std::move(values),
                        .objects = {{kObject, copy}},
                        .part = part_,
                        .first_new_id = kFirstNew};
    if (!is_selected_) {
      request.objects.clear();
      request.target = {128, 128, 0};
    }
    request.memory_limit = memory_limit_;
    SolidProgress progress;
    return RunTool(plugins_, scene_, request, progress);
  }
  auto Act(const std::string& action, std::size_t copy = 0) {
    return Run(kPython, "act", {{"action", action}}, copy);
  }

  static ToolResult ResultOf(std::variant<ToolResult, LoadError> result) {
    if (const auto* error = std::get_if<LoadError>(&result)) {
      ADD_FAILURE() << "error " << static_cast<int>(error->kind) << ' ' << error->detail;
      return {};
    }
    return std::get<ToolResult>(std::move(result));
  }
  static LoadError ErrorFrom(const std::variant<ToolResult, LoadError>& result) {
    if (std::holds_alternative<ToolResult>(result)) {
      ADD_FAILURE() << "it worked";
      return {Kind::kNothingToShow, {}};
    }
    return std::get<LoadError>(result);
  }

  Part& body() { return scene_.objects[0].parts[0]; }

  Scene scene_;
  std::optional<std::size_t> part_;
  bool is_selected_ = true;
  std::uint64_t memory_limit_ = 0;
};

TEST_F(ToolTest, AreDescribedInTheManifest) {
  const auto plugin = std::ranges::find(plugins_.plugins(), kPython, &PluginInfo::id);
  ASSERT_NE(plugin, plugins_.plugins().end());
  ASSERT_EQ(plugin->tools.size(), 3U);
  const PluginInfo::Tool& check = plugin->tools[0];
  EXPECT_EQ(check.name, "Check é");
  EXPECT_EQ(check.about, "Says what it gets.");
  EXPECT_TRUE(check.needs_selection);
  EXPECT_FALSE(plugin->tools[1].needs_selection);
  ASSERT_EQ(check.settings.size(), 7U);
  using SettingKind = PluginInfo::Setting::Kind;
  EXPECT_EQ(check.settings[0].initial, "1.5");
  EXPECT_EQ(check.settings[0].minimum, 1);
  EXPECT_TRUE(check.settings[1].is_whole);
  EXPECT_EQ(check.settings[3].kind, SettingKind::kChoice);
  EXPECT_EQ(check.settings[3].initial, "left");
  EXPECT_EQ(check.settings[5].initial, "#ff8000");
}

TEST_F(ToolTest, AWrongDescriptionMakesThePluginUnusable) {
  const fs::path folder = folder_ / "wrong";
  fs::create_directories(folder);
  const auto read = [&folder](const std::string& tools) {
    std::ofstream(folder / "plugin.json")
        << R"({"id": "a", "name": "A", "interface": "0.4", "kind": "python", "entry": "a",
               "provides": ["tool"], "tools": )"
        << tools << "}";
    return ReadPluginInfo(folder, false).has_value();
  };
  const auto with_setting = [&read](const std::string& setting) {
    return read(R"([{"id": "t", "name": "T", "settings": [)" + setting + "]}]");
  };
  EXPECT_TRUE(read("[]"));
  EXPECT_TRUE(with_setting(R"({"id": "a", "name": "A", "kind": "number"})"));
  EXPECT_FALSE(read(R"([{"id": "t"}])"));
  EXPECT_FALSE(read(R"([{"id": "T x", "name": "T"}])"));
  EXPECT_FALSE(read(R"([{"id": "t", "name": "T"}, {"id": "t", "name": "T"}])"));
  EXPECT_FALSE(with_setting(R"({"id": "a", "name": "A", "kind": "file"})"));
  EXPECT_FALSE(with_setting(R"({"id": "a", "name": "A", "kind": "choice"})"));
  EXPECT_FALSE(
      with_setting(R"({"id": "a", "name": "A", "kind": "number", "minimum": 2, "maximum": 1})"));
  EXPECT_FALSE(with_setting(R"({"id": "a", "name": "A", "kind": "number", "unit": "miles"})"));
}

TEST_F(ToolTest, ValuesAreCorrected) {
  using SettingKind = PluginInfo::Setting::Kind;
  PluginInfo::Setting number{.id = "n", .name = "N", .initial = "5"};
  number.minimum = 1;
  number.maximum = 9;
  EXPECT_EQ(CorrectedValue(number, "2.25"), "2.25");
  EXPECT_EQ(CorrectedValue(number, "100"), "9");
  EXPECT_EQ(CorrectedValue(number, "many"), "5");
  EXPECT_EQ(CorrectedValue(number, "nan"), "5");
  number.is_whole = true;
  EXPECT_EQ(CorrectedValue(number, "2.6"), "3");
  PluginInfo::Setting text{.id = "t", .name = "T", .kind = SettingKind::kText, .initial = ""};
  EXPECT_EQ(CorrectedValue(text, "a\nb"), "a b");
  PluginInfo::Setting color{
      .id = "c", .name = "C", .kind = SettingKind::kColor, .initial = "#000000"};
  EXPECT_EQ(CorrectedValue(color, "#ABCDEF"), "#abcdef");
  EXPECT_EQ(CorrectedValue(color, "red"), "#000000");
}

TEST_F(ToolTest, ANativeToolCanDoEverything) {
  const ToolResult result = ResultOf(Run(kNative, "everything"));
  EXPECT_TRUE(result.is_changed);
  EXPECT_EQ(result.changed, 1U);
  ASSERT_EQ(result.scene.objects.size(), 3U);
  const Object& object = result.scene.objects[0];
  ASSERT_EQ(object.parts.size(), 2U);
  const Part& body = object.parts[0];
  EXPECT_EQ(body.name, "Body");
  EXPECT_EQ(body.filament, 1U);
  EXPECT_FALSE(body.primitive.has_value());
  EXPECT_EQ(body.mesh->triangles().size(), 11U);
  ASSERT_NE(body.surface, nullptr);
  ASSERT_EQ(body.surface->painted.size(), 1U);
  EXPECT_EQ(body.surface->painted[0].triangle, 0U);
  EXPECT_EQ(object.parts[1].role, PartRole::kNegative);
  // Where the tool put it, in the world.
  EXPECT_EQ(object.parts[1].mesh->bounds().minimum, (Vec3d{-50, -60, 0}));
  // The copies of the object are still there, and nothing else has changed.
  EXPECT_EQ(object.instances, scene_.objects[0].instances);
  EXPECT_EQ(result.scene.objects[1], scene_.objects[1]);
  const Object& added = result.scene.objects[2];
  EXPECT_EQ(added.id, kFirstNew);
  EXPECT_EQ(added.instances.size(), 2U);
  EXPECT_EQ(result.added, (Selection{{kFirstNew, 0}, {kFirstNew, 1}}));
  EXPECT_EQ(result.scene.WorldBounds(added, added.instances[1]).minimum, (Vec3d{100, 0, 0}));
}

TEST_F(ToolTest, WithoutAnyChangeTheSceneIsTheSame) {
  const ToolResult result = ResultOf(Run(kNative, "nothing"));
  EXPECT_FALSE(result.is_changed);
  EXPECT_EQ(result.scene, scene_);
}

TEST_F(ToolTest, WrongAnswersAreRefused) {
  for (const char* const tool : {"wrong_index", "wrong_role", "wrong_filament"}) {
    EXPECT_EQ(ErrorFrom(Run(kNative, tool)).kind, Kind::kDamaged) << tool;
  }
  // An object of the user can't get more copies.
  EXPECT_EQ(ErrorFrom(Run(kNative, "move_selected")).kind, Kind::kDamaged);
  EXPECT_EQ(ErrorFrom(Act("many")).kind, Kind::kDamaged);
  EXPECT_EQ(ErrorFrom(Run(kNative, "unknown")).kind, Kind::kUnknownFormat);
  EXPECT_EQ(ErrorFrom(Run("nobody", "unknown")).kind, Kind::kUnknownFormat);
}

TEST_F(ToolTest, CanNotHarmTheApp) {
  EXPECT_EQ(ErrorFrom(Run(kNative, "crash")), (LoadError{Kind::kPluginCrashed, "Bad"}));
  EXPECT_EQ(ErrorFrom(Act("crash")).kind, Kind::kPluginCrashed);
  memory_limit_ = std::uint64_t{400} << 20;
  EXPECT_EQ(ErrorFrom(Act("grow")).kind, Kind::kOutOfMemory);
}

TEST_F(ToolTest, CanBeCanceled) {
  for (const char* const action : {"", "hang", "wait politely"}) {
    const auto start = Clock::now();
    SolidProgress progress;
    std::thread cancel([&progress] {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
      progress.Cancel();
    });
    const bool is_native = *action == '\0';
    const ToolRequest request{.plugin = is_native ? kNative : kPython,
                              .tool = is_native ? "wait" : "act",
                              .values = {{"action", action}},
                              .objects = {{kObject, 0}}};
    EXPECT_EQ(ErrorFrom(RunTool(plugins_, scene_, request, progress)).kind, Kind::kCanceled);
    EXPECT_LT(Clock::now() - start, std::chrono::seconds(10)) << action;
    cancel.join();
  }
}

TEST_F(ToolTest, APythonToolGetsTheSelectionAndTheSettings) {
  const ToolResult result = ResultOf(Run(kPython, "check", {{"length", "20"}, {"text", "ü"}}));
  EXPECT_FALSE(result.is_changed);
  ASSERT_EQ(result.warnings.size(), 2U);
  const Json settings = ToJson(result.warnings[0]);
  EXPECT_EQ(settings["length"].toDouble(), 9);
  EXPECT_EQ(settings["count"].toInt(), 3);
  EXPECT_EQ(settings["yes"].toBool(), true);
  EXPECT_EQ(settings["side"].toString(), "left");
  EXPECT_EQ(settings["text"].toString(), "ü");
  EXPECT_EQ(settings["color"].toArray(), (QJsonArray{255, 128, 0}));
  EXPECT_EQ(settings["filament"].toInt(), 1);
  const Json selection = ToJson(result.warnings[1]);
  EXPECT_EQ(selection["filaments"].toArray().at(1).toArray(), (QJsonArray{0, 255, 0, 255}));
  EXPECT_EQ(selection["selected"].toArray(), (QJsonArray{"Body", "Helper"}));
  const QJsonArray object = selection["objects"].toArray().at(0).toArray();
  EXPECT_EQ(object[0].toString(), "Object é");
  EXPECT_EQ(object[1].toArray().at(0).toArray(),
            (QJsonArray{"Body", "solid", 2, QJsonArray{40, 50, 0}, QJsonArray{60, 70, 10}}));
  EXPECT_EQ(object[1].toArray().at(1).toArray().at(1).toString(), "modifier");
  EXPECT_TRUE(object[1].toArray().at(1).toArray().at(2).isNull());
}

TEST_F(ToolTest, OnlyTheChosenPartIsSelected) {
  part_ = 1;
  const ToolResult result = ResultOf(Run(kPython, "check"));
  const Json selection = ToJson(result.warnings.at(1));
  EXPECT_EQ(selection["selected"].toArray(), (QJsonArray{"Helper"}));
  EXPECT_EQ(selection["objects"].toArray().at(0).toArray().at(1).toArray().size(), 2);
}

TEST_F(ToolTest, WithoutFilamentsASettingForThemIsEmpty) {
  scene_.filaments.clear();
  const ToolResult result = ResultOf(Run(kPython, "check"));
  EXPECT_TRUE(ToJson(result.warnings.at(0))["filament"].isNull());
}

TEST_F(ToolTest, ThePluginSaysWhatWentWrong) {
  const LoadError missing = ErrorFrom(Run(kPython, "missing"));
  EXPECT_EQ(missing.kind, Kind::kImportFailed);
  EXPECT_EQ(missing.detail, "The plugin has no function missing with @mulciber.tool.");
  EXPECT_TRUE(ErrorFrom(Act("raise")).detail.starts_with("ValueError: twelve is"));
  EXPECT_TRUE(ErrorFrom(Act("no filament")).detail.find("doesn't exist") != std::string::npos);
}

TEST_F(ToolTest, NewObjectsStayWhereTheToolPutsThem) {
  if (!kHasSolids) {
    GTEST_SKIP();
  }
  const ToolResult result = ResultOf(Act("add"));
  ASSERT_EQ(result.scene.objects.size(), 4U);
  const Object& corner = result.scene.objects[2];
  EXPECT_EQ(corner.name, "New é");
  EXPECT_EQ(corner.parts[0].name, "Corner");
  EXPECT_EQ(corner.parts[0].color, (Color{1, 2, 3, 255}));
  EXPECT_EQ(result.scene.objects[3].name, "Act");
  const Bounds bounds =
      result.scene.WorldBounds(result.scene.objects[3], result.scene.objects[3].instances[0]);
  EXPECT_EQ(bounds.minimum, (Vec3d{45, -10, 0}));
}

TEST_F(ToolTest, WithoutASelectionNewObjectsGoWhereThereIsRoom) {
  if (!kHasSolids) {
    GTEST_SKIP();
  }
  is_selected_ = false;
  const ToolResult result = ResultOf(Act("add"));
  ASSERT_EQ(result.scene.objects.size(), 4U);
  EXPECT_EQ(result.added.size(), 2U);
  const Bounds both = *result.scene.WorldBounds(result.added);
  EXPECT_NEAR(both.minimum.z, 0, 1e-6);
  EXPECT_NEAR(both.size().x, 55, 1e-4);
  EXPECT_GT(both.minimum.x, 0);
  EXPECT_EQ(result.scene.objects[2].id, kFirstNew);
}

TEST_F(ToolTest, AChangeReachesAllCopies) {
  if (!kHasSolids) {
    GTEST_SKIP();
  }
  // The second copy is mirrored and twice as large, so the drill is half as wide in the object.
  for (const std::size_t copy : {0U, 1U}) {
    const ToolResult result = ResultOf(Act("drill", copy));
    ASSERT_EQ(result.scene.objects.size(), 2U);
    const Part& part = result.scene.objects[0].parts[0];
    EXPECT_TRUE(CheckMesh(*part.mesh).is_solid());
    const double radius = copy == 0 ? 1 : 0.5;
    EXPECT_NEAR(VolumeOf(part), 4000 - 3.14 * radius * radius * 10, 0.2);
    // What wasn't drilled is exactly where it was.
    EXPECT_EQ(part.mesh->bounds(), body().mesh->bounds());
  }
}

TEST_F(ToolTest, PaintingStaysAndHolesAreNotPainted) {
  if (!kHasSolids) {
    GTEST_SKIP();
  }
  // All triangles of the top.
  std::vector<std::uint32_t> top;
  const Mesh& box = *body().mesh;
  for (std::uint32_t i = 0; i < box.triangles().size(); ++i) {
    if (std::ranges::all_of(box.triangles()[i], [&box](std::uint32_t corner) {
          return box.vertices()[corner].z > 9;
        })) {
      top.push_back(i);
    }
  }
  scene_ = WithTrianglesColored(scene_, kObject, 0, top, std::size_t{0});
  for (const std::size_t copy : {0U, 1U}) {
    const ToolResult result = ResultOf(Act("drill", copy));
    const Part& part = result.scene.objects.at(0).parts[0];
    ASSERT_NE(part.surface, nullptr);
    std::size_t painted = 0;
    for (const Triangle& t : part.mesh->triangles()) {
      const bool is_top = std::ranges::all_of(
          t, [&part](std::uint32_t corner) { return part.mesh->vertices()[corner].z > 9.999F; });
      painted += is_top ? 1 : 0;
    }
    EXPECT_GT(painted, 20U);
    ASSERT_EQ(part.surface->painted.size(), painted);
    for (const SurfaceColors::Painted& item : part.surface->painted) {
      for (const std::uint32_t corner : part.mesh->triangles()[item.triangle]) {
        EXPECT_FLOAT_EQ(part.mesh->vertices()[corner].z, 10);
      }
    }
  }
}

TEST_F(ToolTest, PaintingAloneKeepsTheMesh) {
  for (const std::size_t copy : {0U, 1U}) {
    const ToolResult result = ResultOf(Act("paint top", copy));
    EXPECT_TRUE(result.is_changed);
    const Part& part = result.scene.objects[0].parts[0];
    EXPECT_EQ(part.mesh, body().mesh);
    EXPECT_EQ(part.primitive, body().primitive);
    ASSERT_NE(part.surface, nullptr);
    EXPECT_EQ(part.surface->painted.size(), 2U);
  }
}

TEST_F(ToolTest, AnObjectWithoutPartsIsRemoved) {
  if (!kHasSolids) {
    GTEST_SKIP();
  }
  for (const char* const action : {"remove everything", "empty"}) {
    const ToolResult result = ResultOf(Act(action));
    EXPECT_EQ(result.removed, 1U);
    ASSERT_EQ(result.scene.objects.size(), 1U);
    EXPECT_EQ(result.scene.objects[0].id, ObjectId{8});
  }
}

TEST_F(ToolTest, PythonCanUseTheGeometryOfTheApp) {
  if (!kHasSolids) {
    GTEST_SKIP();
  }
  const ToolResult result = ResultOf(Act("solids"));
  const Json facts = ToJson(result.warnings.at(0));
  EXPECT_NEAR(facts["sum"].toDouble(), 1500, 0.01);
  EXPECT_NEAR(facts["difference"].toDouble(), 500, 0.01);
  EXPECT_NEAR(facts["common"].toDouble(), 500, 0.01);
  EXPECT_NEAR(facts["several"].toDouble(), 0, 0.01);
  EXPECT_NEAR(facts["above"].toDouble(), 600, 0.01);
  EXPECT_NEAR(facts["below"].toDouble(), 400, 0.01);
  EXPECT_EQ(facts["empty"].toArray(), (QJsonArray{true, 0}));
  EXPECT_NEAR(facts["mirrored"].toDouble(), 2500, 0.01);
  EXPECT_EQ(facts["turned"].toArray(), (QJsonArray{5, 10, 10}));
  const std::vector<double> volumes = {392.7, 130.9, 523.6, 141.4};
  for (std::size_t i = 0; i < volumes.size(); ++i) {
    const double volume = facts["shapes"].toArray().at(static_cast<qsizetype>(i)).toDouble();
    EXPECT_NEAR(volume, volumes[i], volumes[i] * 0.01) << i;
  }
  const QJsonArray problems = facts["problems"].toArray();
  ASSERT_EQ(problems.size(), 6);
  EXPECT_FALSE(problems.contains("nothing"));
  EXPECT_EQ(ErrorFrom(Act("open mesh")).detail,
            "This needs a closed mesh without faults. Repair it first.");
}

TEST_F(ToolTest, TheExampleDrillsAGrid) {
  if (!kHasSolids) {
    GTEST_SKIP();
  }
  const ToolResult round = ResultOf(Run(kExample, "drill_grid", {{"width", "4"}, {"wall", "2"}}));
  // Three by three.
  EXPECT_NEAR(VolumeOf(round.scene.objects[0].parts[0]), 4000 - 9 * 125.3, 2);
  EXPECT_EQ(round.scene.objects[0].parts[1], scene_.objects[0].parts[1]);
  const ToolResult staggered =
      ResultOf(Run(kExample, "drill_grid",
                   {{"width", "4"}, {"wall", "2"}, {"staggered", "1"}, {"shape", "hexagon"}}));
  const double hexagon = 41.57 * 2.5;
  EXPECT_NEAR(VolumeOf(staggered.scene.objects[0].parts[0]), 4000 - 8 * hexagon, 2);
  const ToolResult none = ResultOf(Run(kExample, "drill_grid", {{"width", "40"}}));
  EXPECT_FALSE(none.is_changed);
  EXPECT_EQ(none.warnings, std::vector<std::string>{"Body is too small for a hole."});
  EXPECT_EQ(ErrorFrom(Run(kExample, "drill_grid", {{"width", "0.1"}, {"wall", "0.1"}})).detail,
            "These would be 9801 holes. Make them larger.");

  const ToolResult painted = ResultOf(Run(kExample, "paint_top"));
  ASSERT_NE(painted.scene.objects[0].parts[0].surface, nullptr);
  EXPECT_EQ(painted.scene.objects[0].parts[0].surface->painted.size(), 2U);
}

}  // namespace
}  // namespace mulciber
