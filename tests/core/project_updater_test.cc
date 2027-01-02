#include "core/io/project_updater.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <pugixml.hpp>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/coloring.h"
#include "core/document/combine.h"
#include "core/document/dimensions.h"
#include "core/document/mesh_extract.h"
#include "core/document/organize.h"
#include "core/document/part_edit.h"
#include "core/document/plates.h"
#include "core/geometry/primitives.h"
#include "core/io/bambu_settings.h"
#include "core/io/package.h"
#include "core/io/project_changes.h"
#include "core/io/project_reader.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

namespace fs = std::filesystem;
using Contents = std::map<std::string, std::string>;

// A cube from 0 to 10, with an attribute that Mulciber doesn't use on its first triangle.
constexpr const char* kCube = R"(<mesh>
    <vertices><vertex x="0" y="0" z="0"/><vertex x="10" y="0" z="0"/><vertex x="10" y="10" z="0"/>
     <vertex x="0" y="10" z="0"/><vertex x="0" y="0" z="10"/><vertex x="10" y="0" z="10"/>
     <vertex x="10" y="10" z="10"/><vertex x="0" y="10" z="10"/></vertices>
    <triangles><triangle v1="0" v2="2" v3="1" paint_supports="4"/><triangle v1="0" v2="3" v3="2"/>
     <triangle v1="4" v2="5" v3="6" paint_color="8"/><triangle v1="4" v2="6" v3="7"/>
     <triangle v1="0" v2="1" v3="5"/><triangle v1="0" v2="5" v3="4"/>
     <triangle v1="1" v2="2" v3="6"/><triangle v1="1" v2="6" v3="5"/>
     <triangle v1="2" v2="3" v3="7"/><triangle v1="2" v2="7" v3="6"/>
     <triangle v1="3" v2="0" v3="4"/><triangle v1="3" v2="4" v3="7"/></triangles>
   </mesh>)";

constexpr const char* kModelStart =
    R"(<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p">
)";

std::string MeshFile(const std::vector<int>& ids) {
  std::string result = std::string(kModelStart) + " <resources>\n";
  for (const int id : ids) {
    result += "  <object id=\"" + std::to_string(id) + "\" type=\"model\">\n   " + kCube +
              "\n  </object>\n";
  }
  return result + " </resources>\n <build/>\n</model>\n";
}

std::string RootObject(int id, const std::string& file, const std::vector<int>& meshes) {
  std::string result = "  <object id=\"" + std::to_string(id) + "\" p:UUID=\"0000000" +
                       std::to_string(id) + "-61cb-4c03-9d28-80fed5dfa1dc\" type=\"model\" " +
                       "custom=\"kept\">\n   <components>\n";
  for (const int mesh : meshes) {
    result += "    <component p:path=\"/3D/Objects/" + file + "\" objectid=\"" +
              std::to_string(mesh) + "\" transform=\"1 0 0 0 1 0 0 0 1 0 0 0\"/>\n";
  }
  return result + "   </components>\n  </object>\n";
}

std::string Item(int object, int x) {
  return "  <item objectid=\"" + std::to_string(object) + "\" p:UUID=\"" + std::to_string(x) +
         "-b1ec\" transform=\"1 0 0 0 1 0 0 0 1 " + std::to_string(x) +
         " 20 0\" printable=\"1\" partnumber=\"n" + std::to_string(x) + "\"/>\n";
}

std::string SettingsFor(int id, const std::string& name, const std::vector<int>& parts) {
  std::string result = "  <object id=\"" + std::to_string(id) + R"(">
    <metadata key="name" value=")" +
                       name + R"("/>
    <metadata key="extruder" value="2"/>
    <metadata key="wall_loops" value=")" +
                       std::to_string(id) + R"("/>
    <metadata face_count="12"/>
)";
  for (const int part : parts) {
    result += "    <part id=\"" + std::to_string(part) + R"(" subtype="normal_part">
      <metadata key="name" value="part )" +
              std::to_string(part) + R"("/>
      <metadata key="source_file" value="x.stl"/>
      <metadata key="secret_setting" value=")" +
              std::to_string(part) + R"("/>
      <mesh_stat face_count="12" edges_fixed="0" degenerate_facets="0" facets_removed="0" facets_reversed="0" backwards_edges="0"/>
    </part>
)";
  }
  return result + "  </object>\n";
}

std::string PlateEntry(int object, int instance, int number) {
  return R"(    <model_instance>
      <metadata key="object_id" value=")" +
         std::to_string(object) + R"("/>
      <metadata key="instance_id" value=")" +
         std::to_string(instance) + R"("/>
      <metadata key="identify_id" value=")" +
         std::to_string(number) + R"("/>
    </model_instance>
)";
}

std::string PlateSettings(int number, const std::string& entries) {
  const std::string n = std::to_string(number);
  return R"(  <plate>
    <metadata key="plater_id" value=")" +
         n + R"("/>
    <metadata key="plater_name" value=""/>
    <metadata key="gcode_file" value="Metadata/plate_)" +
         n + R"(.gcode"/>
    <metadata key="top_file" value="Metadata/top_)" +
         n + R"(.png"/>
)" + entries +
         "  </plate>\n";
}

std::string Relationships(const std::vector<std::pair<std::string, std::string>>& targets) {
  std::string result = R"(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
)";
  int number = 0;
  for (const auto& [target, type] : targets) {
    result.append("  <Relationship Target=\"").append(target).append("\" Id=\"rel-");
    result.append(std::to_string(++number)).append("\" Type=\"").append(type).append("\"/>\n");
  }
  return result + "</Relationships>\n";
}

constexpr const char* kModelType = "http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel";

// Three objects on two sliced plates of 100 x 100 mm. The first has two copies, one on each plate.
// The second has two parts, and settings at certain heights.
Package::NewParts BambuParts() {
  const auto object_id = [](int place) { return "object_id=" + std::to_string(place) + "|"; };
  return {
      {"[Content_Types].xml", R"(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
  <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
  <Default Extension="png" ContentType="image/png"/>
</Types>
)"},
      {"_rels/.rels", Relationships({{"/3D/3dmodel.model", kModelType}})},
      {"3D/3dmodel.model",
       std::string(kModelStart) +
           " <metadata name=\"Application\">BambuStudio-02.07.01.02</metadata>\n"
           " <metadata name=\"Title\">Ü &amp; more</metadata>\n <resources>\n" +
           RootObject(3, "object_1.model", {1}) + RootObject(6, "object_2.model", {4, 5}) +
           RootObject(8, "object_3.model", {7}) + " </resources>\n <build p:UUID=\"abc\">\n" +
           Item(3, 10) + Item(3, 130) + Item(6, 40) + Item(8, 160) + " </build>\n</model>\n"},
      {"3D/_rels/3dmodel.model.rels", Relationships({{"/3D/Objects/object_1.model", kModelType},
                                                     {"/3D/Objects/object_2.model", kModelType},
                                                     {"/3D/Objects/object_3.model", kModelType}})},
      {"3D/Objects/object_1.model", MeshFile({1})},
      {"3D/Objects/object_2.model", MeshFile({4, 5})},
      {"3D/Objects/object_3.model", MeshFile({7})},
      {"Metadata/project_settings.config",
       R"({"filament_colour": ["#112233", "#445566"], "layer_height": "0.2",
           "printable_area": ["0x0", "100x0", "100x100", "0x100"]})"},
      {"Metadata/model_settings.config",
       "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<config>\n" + SettingsFor(3, "first", {1}) +
           SettingsFor(6, "second", {4, 5}) + SettingsFor(8, "third", {7}) +
           PlateSettings(1, PlateEntry(3, 0, 101) + PlateEntry(6, 0, 102)) +
           PlateSettings(2, PlateEntry(3, 1, 103) + PlateEntry(8, 0, 104)) +
           R"(  <assemble>
    <assemble_item object_id="3" instance_id="0" transform="1 0 0 0 1 0 0 0 1 1 0 0" offset="0 0 0"/>
    <assemble_item object_id="3" instance_id="1" transform="1 0 0 0 1 0 0 0 1 2 0 0" offset="0 0 0"/>
    <assemble_item object_id="6" instance_id="0" transform="1 0 0 0 1 0 0 0 1 3 0 0" offset="0 0 0"/>
    <assemble_item object_id="8" instance_id="0" transform="1 0 0 0 1 0 0 0 1 4 0 0" offset="0 0 0"/>
  </assemble>
</config>
)"},
      {"Metadata/_rels/model_settings.config.rels",
       Relationships(
           {{"/Metadata/plate_1.gcode", "http://schemas.bambulab.com/package/2021/gcode"},
            {"/Metadata/plate_2.gcode", "http://schemas.bambulab.com/package/2021/gcode"}})},
      {"Metadata/slice_info.config", R"(<?xml version="1.0" encoding="UTF-8"?>
<config>
  <header>
    <header_item key="X-BBL-Client-Type" value="slicer"/>
  </header>
  <plate>
    <metadata key="index" value="1"/>
    <metadata key="weight" value="5"/>
  </plate>
  <plate>
    <metadata key="index" value="2"/>
  </plate>
</config>
)"},
      {"Metadata/layer_heights_profile.txt",
       object_id(2) + "0;0.2;10;0.2\n" + object_id(3) + "0;0.3;10;0.3\n"},
      {"Metadata/brim_ear_points.txt",
       "brim_points_format_version=1\n" + object_id(3) + "1 2 3 4 5\n"},
      {"Metadata/layer_config_ranges.xml",
       "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<objects>\n <object id=\"2\">\n  <range "
       "min_z=\"1\" max_z=\"2\">\n   <option opt_key=\"wall_loops\">4</option>\n  </range>\n "
       "</object>\n</objects>"},
      {"Metadata/cut_information.xml",
       "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<objects>\n <object id=\"1\">\n  <cut_id "
       "id=\"9\" check_sum=\"1\" connectors_cnt=\"0\"/>\n </object>\n <object id=\"3\">\n  "
       "<cut_id id=\"9\" check_sum=\"1\" connectors_cnt=\"0\"/>\n </object>\n</objects>"},
      {"Metadata/custom_gcode_per_layer.xml", "<custom_gcodes_per_layer/>"},
      {"Metadata/plate_1.gcode", "G1 X1"},
      {"Metadata/plate_1.gcode.md5", "a"},
      {"Metadata/plate_1.json", "{}"},
      {"Metadata/plate_1.png", "picture 1"},
      {"Metadata/top_1.png", "top 1"},
      {"Metadata/plate_2.gcode", "G1 X2"},
      {"Metadata/plate_2.gcode.md5", "b"},
      {"Metadata/plate_2.json", "{}"},
      {"Metadata/plate_2.png", "picture 2"},
      {"Metadata/top_2.png", "top 2"},
      {"Metadata/unknown.bin", std::string("\0\1\2", 3)},
      {"Auxiliaries/Model Pictures/me.png", "author's"}};
}

// The numbers in "object_id=N|..." or in <object id="N">, in order.
std::vector<int> Places(const std::string& text) {
  std::vector<int> result;
  for (const char* const start : {"object_id=", "<object id=\""}) {
    for (std::size_t i = text.find(start); i != std::string::npos; i = text.find(start, i + 1)) {
      result.push_back(std::stoi(text.substr(i + std::string(start).size())));
    }
  }
  return result;
}

// Fails the test if there is no result.
Regrouped Required(std::optional<Regrouped> result) {
  EXPECT_TRUE(result);
  return std::move(result).value_or(Regrouped{});
}

class ProjectUpdaterTest : public testing::Test {
 protected:
  void SetUp() override {
    folder_ =
        fs::path(testing::TempDir()) /
        ("updater_" + std::string(testing::UnitTest::GetInstance()->current_test_info()->name()));
    fs::remove_all(folder_);
    fs::create_directories(folder_);
    path_ = folder_ / "original.3mf";
  }
  void TearDown() override { fs::remove_all(folder_); }

  void Open(const Package::NewParts& parts) {
    ASSERT_FALSE(Package::Create(path_, parts));
    project_ = Load(path_);
    scene_ = WithIds(project_.scene);
    index_ = project_.index;
    before_ = ReadAll(path_);
  }

  static LoadedProject Load(const fs::path& path) {
    LoadProgress progress;
    auto result = LoadProject(path, progress);
    if (!std::holds_alternative<LoadedProject>(result)) {
      ADD_FAILURE() << "can't be read: " << std::get<LoadError>(result).detail;
      return {};
    }
    return std::get<LoadedProject>(std::move(result));
  }

  static Contents ReadAll(const fs::path& path) {
    Contents result;
    auto package = Package::Open(path);
    EXPECT_TRUE(std::holds_alternative<Package>(package));
    for (const std::string& name : std::get<Package>(package).part_names()) {
      result[name] = std::get<Package>(package).Read(name).value_or("damaged");
    }
    return result;
  }

  Scene WithIds(Scene scene) {
    for (Object& object : scene.objects) {
      object.id = NewId();
    }
    return scene;
  }
  ObjectId NewId() { return ObjectId{next_id_++}; }

  // Saves over the file, and reads it again.
  void Save() {
    auto result =
        UpdateProject(scene_, *index_, path_, FileStamp::Of(path_).value_or(FileStamp{}), path_);
    ASSERT_TRUE(std::holds_alternative<ProjectIndexPtr>(result))
        << static_cast<int>(std::get<SaveError>(result));
    index_ = std::get<ProjectIndexPtr>(result);
    after_ = ReadAll(path_);
    saved_ = Load(path_).scene;
  }

  // The names of the package parts that aren't the same, or are gone or new.
  std::set<std::string> Differences() const {
    std::set<std::string> result;
    for (const auto& [name, text] : before_) {
      if (!after_.contains(name) || after_.at(name) != text) {
        result.insert(name);
      }
    }
    for (const auto& [name, text] : after_) {
      if (!before_.contains(name)) {
        result.insert(name);
      }
    }
    return result;
  }

  std::vector<SaveNote::Kind> NoteKinds() const {
    std::vector<SaveNote::Kind> result;
    for (const SaveNote& note : NotesFor(scene_, index_->scene, index_.get())) {
      result.push_back(note.kind);
    }
    return result;
  }

  void Cut(const InstanceId& id, const Vec3d& point) {
    SplitRequest request;
    request.objects = {id};
    request.point = point;
    request.normal = {0, 0, 1};
    request.new_ids = {NewId(), NewId()};
    SolidProgress progress;
    auto result = SplitObjects(scene_, request, progress);
    ASSERT_TRUE(std::holds_alternative<CombineResult>(result));
    scene_ = std::get<CombineResult>(std::move(result)).scene;
  }

  Scene& scene() { return scene_; }
  const Scene& saved() const { return saved_; }
  const Contents& before() const { return before_; }
  const Contents& after() const { return after_; }
  const fs::path& path() const { return path_; }
  const ProjectIndexPtr& index() const { return index_; }

 private:
  fs::path folder_;
  fs::path path_;
  LoadedProject project_;
  ProjectIndexPtr index_;
  Scene scene_;
  Scene saved_;
  Contents before_;
  Contents after_;
  std::uint64_t next_id_ = 1;
};

const std::set<std::string> kSlicing1 = {"Metadata/plate_1.gcode", "Metadata/plate_1.gcode.md5",
                                         "Metadata/plate_1.json", "Metadata/plate_1.png",
                                         "Metadata/top_1.png"};

std::set<std::string> With(std::set<std::string> names, const std::set<std::string>& more) {
  names.insert(more.begin(), more.end());
  return names;
}

TEST_F(ProjectUpdaterTest, WithoutChangesEveryPartStaysTheSame) {
  Open(BambuParts());
  EXPECT_TRUE(NoteKinds().empty());
  Save();
  EXPECT_EQ(Differences(), std::set<std::string>());
}

TEST_F(ProjectUpdaterTest, MovingACopyOnlyChangesWhereItIsAndItsPlate) {
  Open(BambuParts());
  scene().objects[1].instances[0].transform =
      Matrix4::Translation({5, 0, 0}) * scene().objects[1].instances[0].transform;
  EXPECT_EQ(NoteKinds(), std::vector{SaveNote::Kind::kSlicing});
  Save();
  EXPECT_EQ(Differences(), With(kSlicing1, {"3D/3dmodel.model", "Metadata/model_settings.config",
                                            "Metadata/slice_info.config",
                                            "Metadata/_rels/model_settings.config.rels"}));
  // One number of the model.
  std::string expected = before().at("3D/3dmodel.model");
  expected.replace(expected.find("1 40 20 0"), 9, "1 45 20 0");
  EXPECT_EQ(after().at("3D/3dmodel.model"), expected);
  // Nothing refers to what is gone, and the other plate still has everything.
  EXPECT_EQ(after().at("Metadata/_rels/model_settings.config.rels").find("plate_1"),
            std::string::npos);
  const std::string& settings = after().at("Metadata/model_settings.config");
  EXPECT_EQ(settings.find("plate_1.gcode"), std::string::npos);
  EXPECT_NE(settings.find("plate_2.gcode"), std::string::npos);
  EXPECT_EQ(after().at("Metadata/slice_info.config").find("weight"), std::string::npos);
  EXPECT_NE(after().at("Metadata/slice_info.config").find("X-BBL-Client-Type"), std::string::npos);
  // The picture is drawn again. What tells the printer where objects are is gone.
  EXPECT_TRUE(after().at("Metadata/plate_1.png").starts_with("\x89PNG"));
  EXPECT_FALSE(after().contains("Metadata/top_1.png"));
  EXPECT_TRUE(NoteKinds().empty());
}

TEST_F(ProjectUpdaterTest, DeletingAnObjectMovesSettingsThatGoByPlace) {
  Open(BambuParts());
  scene() = Without(scene(), {{scene().objects[0].id, 0}, {scene().objects[0].id, 1}});
  Save();
  EXPECT_FALSE(after().contains("3D/Objects/object_1.model"));
  EXPECT_EQ(after().at("3D/_rels/3dmodel.model.rels").find("object_1"), std::string::npos);
  EXPECT_EQ(after().at("3D/3dmodel.model").find("objectid=\"3\""), std::string::npos);
  EXPECT_EQ(after().at("Metadata/layer_heights_profile.txt"),
            "object_id=1|0;0.2;10;0.2\nobject_id=2|0;0.3;10;0.3\n");
  EXPECT_EQ(after().at("Metadata/brim_ear_points.txt"),
            "brim_points_format_version=1\nobject_id=2|1 2 3 4 5\n");
  EXPECT_EQ(Places(after().at("Metadata/layer_config_ranges.xml")), std::vector{1});
  EXPECT_EQ(Places(after().at("Metadata/cut_information.xml")), std::vector{2});
  const std::string& settings = after().at("Metadata/model_settings.config");
  EXPECT_EQ(settings.find("object_id=\"3\""), std::string::npos);
  EXPECT_EQ(settings.find("value=\"first\""), std::string::npos);
  EXPECT_EQ(after().at("Metadata/custom_gcode_per_layer.xml"), "<custom_gcodes_per_layer/>");
  ASSERT_EQ(saved().objects.size(), 2U);
  EXPECT_EQ(saved().objects[1].name, "third");
}

TEST_F(ProjectUpdaterTest, DeletingEverythingLeavesNothingToBuild) {
  Open(BambuParts());
  scene().objects.clear();
  const auto result =
      UpdateProject(scene(), *index(), path(), FileStamp::Of(path()).value_or(FileStamp{}), path());
  ASSERT_TRUE(std::holds_alternative<ProjectIndexPtr>(result));
  const std::string model = ReadAll(path()).at("3D/3dmodel.model");
  EXPECT_EQ(model.find("<item"), std::string::npos);
  EXPECT_EQ(model.find("<object"), std::string::npos);
}

TEST_F(ProjectUpdaterTest, DeletingACopyKeepsTheOther) {
  Open(BambuParts());
  scene() = Without(scene(), {{scene().objects[0].id, 0}});
  Save();
  EXPECT_TRUE(after().contains("Metadata/plate_2.gcode"));
  EXPECT_FALSE(after().contains("Metadata/plate_1.gcode"));
  pugi::xml_document document;
  document.load_string(after().at("Metadata/model_settings.config").c_str());
  const pugi::xml_node plate = document.child("config").child("plate").next_sibling("plate");
  // It is the first copy now, but keeps the number that the G-code has.
  EXPECT_EQ(ToText(plate.child("model_instance")),
            "<model_instance><metadata key=\"object_id\" value=\"3\"/><metadata "
            "key=\"instance_id\" value=\"0\"/><metadata key=\"identify_id\" value=\"103\"/>"
            "</model_instance>");
  const pugi::xml_node assembly = document.child("config").child("assemble").first_child();
  EXPECT_EQ(assembly.attribute("instance_id").as_int(-1), 0);
  EXPECT_STREQ(assembly.attribute("transform").value(), "1 0 0 0 1 0 0 0 1 2 0 0");
}

TEST_F(ProjectUpdaterTest, ADuplicateTakesItsSettingsAlongAndSharesTheMesh) {
  Open(BambuParts());
  scene() =
      WithCopies(scene(), scene(), {{scene().objects[1].id, 0}}, [this] { return NewId(); }).scene;
  Save();
  ASSERT_EQ(saved().objects.size(), 4U);
  const Object& copy = saved().objects[3];
  EXPECT_EQ(copy.name, "second");
  EXPECT_EQ(copy.parts[1].mesh, saved().objects[1].parts[1].mesh);
  EXPECT_EQ(copy.parts[1].name, "part 5");
  ASSERT_NE(copy.file_data, nullptr);
  EXPECT_NE(copy.file_data->settings.find("key=\"wall_loops\" value=\"6\""), std::string::npos);
  EXPECT_NE(copy.parts[1].file_data->settings.find("secret_setting"), std::string::npos);
  EXPECT_EQ(Places(after().at("Metadata/layer_heights_profile.txt")), (std::vector{2, 3, 4}));
  EXPECT_EQ(Places(after().at("Metadata/layer_config_ranges.xml")), (std::vector{2, 4}));
  EXPECT_EQ(before().at("3D/Objects/object_2.model"), after().at("3D/Objects/object_2.model"));
  // Numbers of copies stay unique.
  std::set<std::string> numbers;
  pugi::xml_document document;
  document.load_string(after().at("Metadata/model_settings.config").c_str());
  for (const pugi::xpath_node node :
       document.select_nodes("//model_instance/metadata[@key='identify_id']/@value")) {
    EXPECT_TRUE(numbers.insert(node.attribute().value()).second);
  }
  EXPECT_EQ(numbers.size(), 5U);
}

TEST_F(ProjectUpdaterTest, ACutObjectGetsNewMeshesAndLosesWhatWasAboutTheOld) {
  Open(BambuParts());
  Cut({scene().objects[2].id, 0}, {160, 20, 5});
  EXPECT_EQ(NoteKinds(), (std::vector{SaveNote::Kind::kSlicing, SaveNote::Kind::kHeightSettings,
                                      SaveNote::Kind::kCutLink}));
  Save();
  ASSERT_EQ(saved().objects.size(), 4U);
  EXPECT_EQ(saved().objects[2].name, "third");
  EXPECT_EQ(saved().objects[3].name, "third");
  EXPECT_NEAR(saved().objects[2].parts[0].mesh->bounds().size().z, 5, 1e-5);
  EXPECT_FALSE(after().contains("3D/Objects/object_3.model"));
  EXPECT_EQ(before().at("Metadata/plate_1.gcode"), after().at("Metadata/plate_1.gcode"));
  EXPECT_EQ(Places(after().at("Metadata/layer_heights_profile.txt")), std::vector{2});
  EXPECT_FALSE(after().contains("Metadata/brim_ear_points.txt"));
  EXPECT_EQ(Places(after().at("Metadata/cut_information.xml")), std::vector{1});
  for (std::size_t i = 2; i < 4; ++i) {
    const std::string settings = saved().objects[i].parts[0].file_data->settings;
    EXPECT_NE(settings.find("secret_setting"), std::string::npos);
    EXPECT_EQ(settings.find("source_file"), std::string::npos);
    EXPECT_EQ(saved().objects[i].parts[0].filament, 1U);
    // Both kinds of painting are still there.
    const Part& part = saved().objects[i].parts[0];
    EXPECT_EQ(part.surface == nullptr, i == 3);
    EXPECT_EQ(part.file_data->attributes != nullptr, i == 3);
  }
  // Bambu Studio goes by the number alone when it shares meshes.
  std::multiset<int> ids;
  for (const auto& [name, text] : after()) {
    if (name.ends_with(".model")) {
      for (const int id : Places(text)) {
        ids.insert(id);
      }
    }
  }
  EXPECT_EQ(ids.size(), std::set<int>(ids.begin(), ids.end()).size());
  // What was said once isn't said again.
  EXPECT_TRUE(NoteKinds().empty());
}

TEST_F(ProjectUpdaterTest, WhatIsUndoneAfterSavingComesBackWithEverything) {
  Open(BambuParts());
  const Scene original = scene();
  scene() = Without(scene(), {{scene().objects[1].id, 0}});
  Save();
  EXPECT_FALSE(after().contains("3D/Objects/object_2.model"));
  scene() = original;
  Save();
  const Object& object = saved().objects.at(1);
  EXPECT_EQ(object.name, "second");
  EXPECT_NE(object.file_data->settings.find("wall_loops"), std::string::npos);
  EXPECT_EQ(object.file_data->layer_heights, "0;0.2;10;0.2");
  const PartFileData& part = *object.parts[0].file_data;
  ASSERT_NE(part.attributes, nullptr);
  EXPECT_EQ(part.attributes->at(0).name, "paint_supports");
  EXPECT_EQ(part.attributes->at(0).text, "4");
  EXPECT_EQ(object.parts[0].surface->paint_text, "8");
  EXPECT_EQ(Places(after().at("Metadata/layer_config_ranges.xml")), std::vector{2});
}

TEST_F(ProjectUpdaterTest, SavingAgainOnlyChangesWhatIsNew) {
  Open(BambuParts());
  Cut({scene().objects[2].id, 0}, {160, 20, 5});
  Save();
  const Contents first = after();
  Save();
  EXPECT_EQ(after(), first);
  scene().objects[0].instances[0].transform =
      Matrix4::Translation({0, 3, 0}) * scene().objects[0].instances[0].transform;
  Save();
  EXPECT_EQ(saved().objects.size(), 4U);
  for (const auto& [name, text] : first) {
    if (name.starts_with("3D/Objects/")) {
      EXPECT_EQ(after().at(name), text) << name;
    }
  }
}

TEST_F(ProjectUpdaterTest, ACopyThatWasMovedToAnotherPlateIsListedThere) {
  Open(BambuParts());
  scene().objects[1].instances[0].transform =
      Matrix4::Translation({120, 50, 0}) * scene().objects[1].instances[0].transform;
  Save();
  EXPECT_FALSE(after().contains("Metadata/plate_1.gcode"));
  EXPECT_FALSE(after().contains("Metadata/plate_2.gcode"));
  EXPECT_FALSE(after().contains("Metadata/_rels/model_settings.config.rels"));
  EXPECT_EQ(saved().objects[1].instances[0].plate, 1U);
}

TEST_F(ProjectUpdaterTest, NewObjectsGetSettingsAndStayPrimitives) {
  Open(BambuParts());
  const Primitive box{PrimitiveShape::kBox, {20, 20, 20}, 0, 0};
  Object object;
  object.id = NewId();
  object.name = "Box <1>";
  Part part;
  part.name = object.name;
  part.mesh = MakePrimitive(box);
  part.primitive = box;
  object.parts = {part};
  object.instances = {{0, Matrix4::Translation({70, 70, 0})}};
  scene().objects.push_back(object);
  Save();
  ASSERT_EQ(saved().objects.size(), 4U);
  const Object& read = saved().objects[3];
  EXPECT_EQ(read.name, "Box <1>");
  EXPECT_EQ(read.parts[0].primitive, box);
  EXPECT_EQ(read.parts[0].filament, 0U);
  EXPECT_EQ(read.instances[0].plate, 0U);
  EXPECT_NE(after().at("[Content_Types].xml").find("\"json\""), std::string::npos);
  EXPECT_NE(after().at("_rels/.rels").find("/Metadata/mulciber.json"), std::string::npos);
  // Without the box, nothing of ours stays.
  scene().objects.pop_back();
  Save();
  EXPECT_FALSE(after().contains("Metadata/mulciber.json"));
  EXPECT_EQ(after().at("_rels/.rels").find("mulciber"), std::string::npos);
}

TEST_F(ProjectUpdaterTest, KeepsDimensionsInAnOwnPart) {
  Open(BambuParts());
  scene().objects[0].id = NewId();
  scene().objects[1].id = NewId();
  const InstanceId first{scene().objects[0].id, 0};
  const InstanceId second{scene().objects[1].id, 0};
  const auto corner = [this](const InstanceId& id) {
    return scene().WorldBounds(Selection{id})->minimum;
  };
  const double length = Length(corner(first) - corner(second));
  scene().dimensions = {{Dimension::Kind::kDistance,
                         {MakeDimensionEnd(scene(), first, corner(first)),
                          MakeDimensionEnd(scene(), second, corner(second))}}};
  Save();
  ASSERT_EQ(saved().dimensions.size(), 1U);
  const auto line = LineOf(saved(), saved().dimensions[0]);
  ASSERT_TRUE(line);
  EXPECT_NEAR(line->Length(), length, 1e-3);
  scene().dimensions.clear();
  Save();
  EXPECT_FALSE(after().contains("Metadata/mulciber.json"));
}

TEST_F(ProjectUpdaterTest, NewTextStaysText) {
  Open(BambuParts());
  TextShape text{.text = "I", .font = "Any", .use = TextUse::kCut};
  text.glyphs = {{{{0, 0}, {{.end = {0.2, 0}}, {.end = {0.2, 1}}, {.end = {0, 1}}}}}};
  text.lines = {{{{0, 0, {0, 0}}}, 1, 0.2}};
  Part part;
  part.name = "I";
  part.role = PartRole::kNegative;
  part.mesh = MakeText(text);
  ASSERT_TRUE(part.mesh);
  part.text = std::make_shared<const TextShape>(text);
  scene().objects[0].parts.push_back(part);
  Save();
  const Part& read = saved().objects[0].parts.back();
  EXPECT_EQ(read.role, PartRole::kNegative);
  ASSERT_TRUE(read.text);
  EXPECT_EQ(*read.text, text);
}

TEST_F(ProjectUpdaterTest, AddsPlatesAndTakesThemAwayAgain) {
  Open(BambuParts());
  const std::size_t old_count = scene().plates.size();
  const Scene old_scene = scene();
  while (scene().plates.size() < 5) {
    scene() = WithPlateAdded(scene()).value_or(Scene{});
  }
  scene().objects[0].instances[0].plate = 4;  // At the same place on it.
  const Vec3d corner = scene().objects[0].instances[0].transform.TransformPoint({});
  Save();
  ASSERT_EQ(saved().plates.size(), 5U);
  EXPECT_EQ(saved().objects[0].instances[0].plate, 4U);
  EXPECT_NEAR(Length(saved().objects[0].instances[0].transform.TransformPoint({}) - corner), 0,
              1e-6);
  EXPECT_TRUE(after().contains("Metadata/plate_5.png"));
  EXPECT_NE(after().at("[Content_Types].xml").find("\"png\""), std::string::npos);
  const auto once = after();
  Save();
  EXPECT_EQ(after(), once);

  scene() = old_scene;
  Save();
  EXPECT_EQ(saved().plates.size(), old_count);
  EXPECT_FALSE(after().contains("Metadata/plate_5.png"));
}

// What a file says about a plate goes with it when it gets another number.
TEST_F(ProjectUpdaterTest, RemovingAPlateRenumbersTheOthers) {
  Package::NewParts parts = BambuParts();
  for (auto& [name, text] : parts) {
    if (name == "Metadata/project_settings.config") {
      text.insert(text.size() - 1,
                  R"(, "wipe_tower_x": ["11", "22.5"], "wipe_tower_y" : ["33","44"])");
    } else if (name == "Metadata/model_settings.config") {
      const std::string second = R"(<metadata key="plater_id" value="2"/>)";
      text.insert(text.find(second) + second.size(),
                  R"(<metadata key="bed_type" value="Cool Plate"/>)");
    }
  }
  for (auto& [name, text] : parts) {
    if (name == "Metadata/custom_gcode_per_layer.xml") {
      text = R"(<?xml version="1.0" encoding="utf-8"?><custom_gcodes_per_layer>
<plate><plate_info id="1"/><layer top_z="1" type="1"/></plate>
<plate><plate_info id="2"/><layer top_z="7" type="1"/><mode value="SingleExtruder"/></plate>
</custom_gcodes_per_layer>)";
    }
  }
  parts.emplace_back("Metadata/filament_sequence.json", "{}");
  Open(parts);
  const Scene old_scene = scene();
  const auto without = WithoutPlate(scene(), 0);
  ASSERT_TRUE(without);
  scene() = *without;
  scene().plates[0].name = "new & name";
  Save();
  ASSERT_EQ(saved().plates.size(), 1U);
  EXPECT_EQ(saved().plates[0].name, "new & name");
  ASSERT_EQ(saved().objects.size(), 2U);
  EXPECT_EQ(saved().objects[0].instances.at(0).plate, 0U);
  EXPECT_EQ(saved().objects[0].instances.at(0).transform,
            old_scene.objects[0].instances[1].transform);
  EXPECT_FALSE(after().contains("Metadata/plate_1.gcode"));
  EXPECT_FALSE(after().contains("Metadata/plate_2.gcode"));
  EXPECT_FALSE(after().contains("Metadata/filament_sequence.json"));
  EXPECT_TRUE(after().contains("Metadata/plate_1.png"));
  EXPECT_FALSE(after().contains("Metadata/plate_2.png"));
  const std::string settings = after().at("Metadata/model_settings.config");
  EXPECT_NE(settings.find(R"(key="bed_type" value="Cool Plate")"), std::string::npos);
  EXPECT_NE(settings.find(R"(key="plater_id" value="1")"), std::string::npos);
  EXPECT_EQ(settings.find(R"(key="plater_id" value="2")"), std::string::npos);
  EXPECT_EQ(settings.find("plate_2"), std::string::npos);
  const std::string layers = after().at("Metadata/custom_gcode_per_layer.xml");
  EXPECT_NE(layers.find(R"(<plate_info id="1" />)"), std::string::npos) << layers;
  EXPECT_NE(layers.find("top_z=\"7\""), std::string::npos);
  EXPECT_EQ(layers.find("top_z=\"1\""), std::string::npos);
  const auto project = nlohmann::json::parse(after().at("Metadata/project_settings.config"));
  EXPECT_EQ(project.at("wipe_tower_x"), nlohmann::json({"22.5"}));
  EXPECT_EQ(project.at("wipe_tower_y"), nlohmann::json({"44"}));
  EXPECT_EQ(project.at("layer_height"), "0.2");
  const auto once = after();
  Save();
  EXPECT_EQ(after(), once);

  // Undone after saving.
  scene() = old_scene;
  Save();
  EXPECT_EQ(saved().plates.size(), 2U);
  EXPECT_EQ(saved().objects[0].instances.size(), 2U);
  const std::string both = after().at("Metadata/custom_gcode_per_layer.xml");
  EXPECT_LT(both.find("top_z=\"1\""), both.find("top_z=\"7\""));
  EXPECT_EQ(
      nlohmann::json::parse(after().at("Metadata/project_settings.config")).at("wipe_tower_x"),
      nlohmann::json({"11", "22.5"}));
}

// Another plate is only for looking, since the printer stays the same.
TEST_F(ProjectUpdaterTest, AnotherSizeOfThePlateIsNotSaved) {
  Open(BambuParts());
  scene() = WithBed(scene(), {300, 300, 300}, false);
  EXPECT_TRUE(NoteKinds().empty());
  Save();
  EXPECT_EQ(Differences(), std::set<std::string>());
  EXPECT_EQ(saved().bed.width_mm, 100);
}

// Its place in the world changes with the number of columns, but not that on its plate.
TEST_F(ProjectUpdaterTest, AddingAPlateKeepsTheSlicingOfTheOthers) {
  Open(BambuParts());
  scene() = WithPlateAdded(scene()).value_or(Scene{});
  EXPECT_EQ(std::ranges::count(NoteKinds(), SaveNote::Kind::kSlicing), 0);
  Save();
  EXPECT_TRUE(after().contains("Metadata/plate_1.gcode"));
}

// Bambu Studio cuts a hole only out of the parts before it.
TEST_F(ProjectUpdaterTest, HolesComeAfterThePartsTheyCut) {
  Open(BambuParts());
  const InstanceId first{scene().objects[0].id, 0};
  const InstanceId second{scene().objects[1].id, 0};
  auto added = WithHole(scene(), first, PrimitiveShape::kCylinder, "Cylinder");
  ASSERT_TRUE(added);
  auto group = Grouped(added->scene, {first, second}, "Group", ObjectId{100});
  ASSERT_TRUE(group);
  scene() = std::move(group->scene);
  Save();
  const auto object = std::ranges::find(saved().objects, "Group", &Object::name);
  ASSERT_NE(object, saved().objects.end());
  std::vector<PartRole> roles;
  std::ranges::transform(object->parts, std::back_inserter(roles), &Part::role);
  const auto hole = std::ranges::find(roles, PartRole::kNegative);
  ASSERT_NE(hole, roles.end());
  EXPECT_GT(std::ranges::count(roles, PartRole::kNormal), 1);
  EXPECT_EQ(std::find(hole, roles.end(), PartRole::kNormal), roles.end());
  // Saving again changes nothing.
  const auto once = after();
  Save();
  EXPECT_EQ(after(), once);
}

TEST_F(ProjectUpdaterTest, HolesBecomeNegativeParts) {
  Open(BambuParts());
  const InstanceId copy{scene().objects[1].id, 0};
  const std::size_t old_count = scene().objects[1].parts.size();
  auto added = WithHole(scene(), copy, PrimitiveShape::kCylinder, "Cylinder");
  ASSERT_TRUE(added);
  // The same hole twice shares its mesh.
  const Object& object = added->scene.objects[1];
  const Part hole = object.parts.back();
  auto twice = WithPartAdded(added->scene, copy, hole,
                             added->scene.WorldTransform(object.instances[0]) * hole.transform);
  ASSERT_TRUE(twice);
  scene() = *std::move(twice);
  EXPECT_EQ(std::ranges::count(NoteKinds(), SaveNote::Kind::kLeftOutParts), 0);
  Save();
  const std::vector<Part>& read = saved().objects.at(1).parts;
  ASSERT_EQ(read.size(), old_count + 2);
  for (std::size_t i = old_count; i < read.size(); ++i) {
    const Part& expected = scene().objects[1].parts[i];
    EXPECT_EQ(read[i].role, PartRole::kNegative);
    EXPECT_EQ(read[i].name, "Cylinder");
    EXPECT_EQ(read[i].primitive, expected.primitive);
    EXPECT_NEAR(
        Length(read[i].transform.TransformPoint({}) - expected.transform.TransformPoint({})), 0,
        1e-6);
  }
  EXPECT_EQ(read[0].role, PartRole::kNormal);
  EXPECT_NE(after().at("Metadata/model_settings.config").find("subtype=\"negative_part\""),
            std::string::npos);
  // Saving again changes nothing.
  const auto once = after();
  Save();
  EXPECT_EQ(after(), once);
}

TEST_F(ProjectUpdaterTest, AGroupOfItsObjectsReadsBackAsOneObject) {
  Open(BambuParts());
  const Bounds bounds = scene().WorldBounds().value_or(Bounds{});
  auto grouped = Required(
      Grouped(scene(), {{scene().objects[1].id, 0}, {scene().objects[2].id, 0}}, "both", NewId()));
  scene() = std::move(grouped.scene);
  const std::vector<SaveNote::Kind> notes = NoteKinds();
  for (const SaveNote::Kind kind : {SaveNote::Kind::kObjectSettings,
                                    SaveNote::Kind::kHeightSettings, SaveNote::Kind::kCutLink}) {
    EXPECT_NE(std::ranges::find(notes, kind), notes.end());
  }
  Save();
  ASSERT_EQ(saved().objects.size(), 2U);
  EXPECT_EQ(saved().objects[1].name, "both");
  ASSERT_EQ(saved().objects[1].parts.size(), 3U);
  EXPECT_EQ(saved().objects[1].parts[2].name, "third");
  EXPECT_NEAR(Length(saved().WorldBounds().value_or(Bounds{}).center() - bounds.center()), 0, 1e-6);
  // The meshes are the same, so they aren't written again.
  EXPECT_EQ(after().at("3D/Objects/object_3.model"), before().at("3D/Objects/object_3.model"));

  auto ungrouped =
      Required(Ungrouped(scene(), {{scene().objects[1].id, 0}}, [this] { return NewId(); }));
  scene() = std::move(ungrouped.scene);
  EXPECT_EQ(std::ranges::count(NoteKinds(), SaveNote::Kind::kObjectSettings), 0);
  Save();
  EXPECT_EQ(saved().objects.size(), 4U);
  EXPECT_NEAR(Length(saved().WorldBounds().value_or(Bounds{}).center() - bounds.center()), 0, 1e-6);
}

TEST_F(ProjectUpdaterTest, WritesWhatWasExtractedFromAMesh) {
  Open(BambuParts());
  const Bounds bounds = scene().WorldBounds().value_or(Bounds{});
  // Closing needs an operation that a build can leave out.
  const ExtractOptions options{.closes = FindOperation("fill_holes") != nullptr};
  for (const bool as_parts : {false, true}) {
    const EditedPart place{{scene().objects[0].id, 0}, 0};
    const Part part = scene().objects[0].parts[0];
    const MeshElements elements(part.mesh);
    ElementSet triangles = elements.None(ElementKind::kTriangle);
    triangles.Set(0, true);
    triangles.Set(1, true);
    SolidProgress progress;
    MemoryBudget memory;
    const auto extracted = Extract(part, elements, triangles, options, progress, memory);
    ASSERT_TRUE(std::holds_alternative<ExtractedParts>(extracted));
    const std::size_t objects = scene().objects.size();
    const std::size_t parts = scene().objects[0].parts.size();
    scene() = WithExtracted(scene(), place, std::get<ExtractedParts>(extracted), as_parts, "piece",
                            [this] { return NewId(); });
    Save();
    ASSERT_EQ(saved().objects.size(), objects + (as_parts ? 0 : 1));
    ASSERT_EQ(saved().objects[0].parts.size(), parts + (as_parts ? 1 : 0));
    const Part& piece = as_parts ? saved().objects[0].parts[1] : saved().objects[1].parts[0];
    EXPECT_EQ(piece.name, "piece");
    EXPECT_EQ(piece.mesh->triangles().size(),
              std::get<ExtractedParts>(extracted).pieces[0].mesh->triangles().size());
    EXPECT_NEAR(Length(saved().WorldBounds().value_or(Bounds{}).center() - bounds.center()), 0,
                1e-6);
  }
}

// The numbers after "extruder" of an object and its parts.
std::string FilamentsIn(const Contents& contents, const std::string& name) {
  const std::string& text = contents.at("Metadata/model_settings.config");
  const std::size_t start = text.rfind("<object", text.find("value=\"" + name + "\""));
  const std::string object = text.substr(start, text.find("</object>", start) - start);
  const std::string key = "key=\"extruder\" value=\"";
  std::string result;
  for (std::size_t i = object.find(key); i != std::string::npos; i = object.find(key, i + 1)) {
    result += object[i + key.size()];
  }
  return result;
}

TEST_F(ProjectUpdaterTest, TheFilamentOfALonePartIsThatOfTheObject) {
  // Bambu Studio only looks there.
  Open(BambuParts());
  Object lone;
  lone.id = NewId();
  lone.name = "lone";
  lone.instances = {{}};
  Part part;
  part.name = "part";
  part.mesh = MakeBox({10, 10, 10});
  part.filament = 1;
  lone.parts = {part};
  Object pair = lone;
  pair.id = NewId();
  pair.name = "pair";
  pair.parts.push_back(part);
  scene().objects.push_back(lone);
  scene().objects.push_back(pair);
  Save();
  EXPECT_EQ(FilamentsIn(after(), "lone")[0], '2');
  EXPECT_EQ(FilamentsIn(after(), "pair"), "122");
  // The same when an object from the file is changed.
  const std::size_t last = scene().objects.size() - 2;
  scene() = WithObjectsColored(scene(), {lone.id}, std::size_t{0}, true);
  Save();
  EXPECT_EQ(FilamentsIn(after(), "lone")[0], '1');
  EXPECT_EQ(saved().objects[last].parts[0].filament, 0U);
}

TEST_F(ProjectUpdaterTest, ColoredObjectsAndFacesReadBackAndKeepOtherPainting) {
  Open(BambuParts());
  const ObjectId id = scene().objects[0].id;
  const Part before_part = scene().objects[0].parts[0];
  scene() = WithObjectsColored(scene(), {id}, std::size_t{0}, true);
  const std::vector<std::uint32_t> face = {0, 1};
  scene() = WithTrianglesColored(scene(), id, 0, face, std::size_t{1});
  // It has a copy on each plate, and slicing is no longer right there. Nothing else is lost.
  EXPECT_EQ(NoteKinds(), (std::vector{SaveNote::Kind::kSlicing, SaveNote::Kind::kSlicing}));
  Save();
  const Part& part = saved().objects[0].parts[0];
  EXPECT_EQ(part.filament, 0U);
  ASSERT_TRUE(part.surface);
  ASSERT_EQ(part.surface->painted.size(), 3U);  // One was painted before.
  EXPECT_EQ(part.surface->TextOf(part.surface->painted[1]), "8");
  // Supports on the first triangle.
  EXPECT_NE(part.file_data->attributes, nullptr);
  EXPECT_EQ(before_part.mesh->triangles().size(), part.mesh->triangles().size());
}

TEST_F(ProjectUpdaterTest, WritesChangedColorsOfFilaments) {
  Package::NewParts parts = BambuParts();
  for (auto& [name, text] : parts) {
    if (name == "Metadata/project_settings.config") {
      text = R"({"filament_colour": ["#112233", "#445566"], "layer_height": "0.2",
          "filament_multi_colour": ["#112233 #aabbcc", "#445566"]})";
    }
  }
  Open(parts);
  scene().filaments[1] = {255, 128, 0, 255};
  // Both plates.
  EXPECT_EQ(NoteKinds(), std::vector(2, SaveNote::Kind::kSlicing));
  Save();
  const std::string& text = after().at("Metadata/project_settings.config");
  EXPECT_EQ(saved().filaments, scene().filaments);
  EXPECT_NE(text.find("\"#112233 #aabbcc\""), std::string::npos) << text;
  EXPECT_NE(text.find("\"layer_height\": \"0.2\""), std::string::npos) << text;
  EXPECT_EQ(text.find("#445566"), std::string::npos) << text;
  // And back, now that the file has the new one.
  scene().filaments[1] = {0x44, 0x55, 0x66, 255};
  Save();
  EXPECT_EQ(saved().filaments, scene().filaments);
}

TEST_F(ProjectUpdaterTest, FilamentsThatTheFileDoesNotHaveBecomeTheFirst) {
  Open(BambuParts());
  scene().filaments.push_back({1, 2, 3, 255});
  scene().objects[1].parts[0].filament = 2;
  EXPECT_EQ(NoteKinds(), (std::vector{SaveNote::Kind::kSlicing, SaveNote::Kind::kNewFilaments}));
  Save();
  EXPECT_EQ(saved().objects[1].parts[0].filament, 0U);
  EXPECT_EQ(saved().objects[1].parts[1].filament, 1U);
}

TEST_F(ProjectUpdaterTest, SavesFilesOfOtherProgramsWithoutProductionExtension) {
  const std::string mesh = kCube;
  const std::string model =
      R"(<m:model unit="inch" xmlns:m="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" xmlns:z="urn:z"><m:metadata name="Application">Other</m:metadata><m:resources>)";
  std::string cube = "<m:object id=\"1\" name=\"one\" z:extra=\"x\">" + mesh + "</m:object>";
  for (const char* const name : {"mesh", "vertices", "vertex ", "triangles", "triangle "}) {
    for (const char* const start : {"<", "</"}) {
      const std::string old = std::string(start) + name;
      for (std::size_t i = cube.find(old); i != std::string::npos; i = cube.find(old, i + 4)) {
        cube.insert(i + std::string(start).size(), "m:");
      }
    }
  }
  Open({{"[Content_Types].xml", BambuParts()[0].second},
        {"_rels/.rels", Relationships({{"3D/3dmodel.model", kModelType}})},
        {"3D/3dmodel.model",
         model + cube + "</m:resources><m:build><m:item objectid=\"1\"/><m:item objectid=\"1\" " +
             "transform=\"1 0 0 0 1 0 0 0 1 2 0 0\"/></m:build></m:model>"},
        {"other/notes.txt", "kept"}});
  ASSERT_EQ(scene().objects.size(), 1U);
  Cut({scene().objects[0].id, 1}, {60, 100, 127});
  ASSERT_EQ(scene().objects.size(), 3U);
  Save();
  ASSERT_EQ(saved().objects.size(), 3U);
  EXPECT_EQ(saved().objects[0].name, "one");
  for (std::size_t i = 0; i < 3; ++i) {
    const Bounds expected =
        scene().WorldBounds(scene().objects[i], scene().objects[i].instances[0]);
    const Bounds actual = saved().WorldBounds(saved().objects[i], saved().objects[i].instances[0]);
    EXPECT_NEAR(Length(expected.minimum - actual.minimum), 0, 1e-4);
    EXPECT_NEAR(Length(expected.maximum - actual.maximum), 0, 1e-4);
  }
  EXPECT_NE(after().at("3D/3dmodel.model").find(cube), std::string::npos);
  EXPECT_EQ(after().at("other/notes.txt"), "kept");
}

TEST_F(ProjectUpdaterTest, WritesNothingIfAnotherProgramChangedTheOriginal) {
  Open(BambuParts());
  const FileStamp stamp = FileStamp::Of(path()).value_or(FileStamp{});
  std::ofstream(path(), std::ios::app) << "more";
  const auto result = UpdateProject(scene(), *index(), path(), stamp, path());
  EXPECT_EQ(std::get<SaveError>(result), SaveError::kOriginalChanged);
}

TEST_F(ProjectUpdaterTest, AShearedObjectReadsBackExactly) {
  Open(BambuParts());
  Matrix4 shear;
  shear.at(0, 1) = 1.0 / 3;
  shear.at(2, 2) = -1;
  Matrix4& transform = scene().objects[2].instances[0].transform;
  transform = transform * shear;
  Save();
  const Matrix4 expected = scene().WorldTransform(scene().objects[2].instances[0]);
  const Matrix4 actual = saved().WorldTransform(saved().objects[2].instances[0]);
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 4; ++column) {
      EXPECT_NEAR(actual.at(row, column), expected.at(row, column), 1e-12);
    }
  }
}

}  // namespace
}  // namespace mulciber
