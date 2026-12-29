#include "core/io/project_reader.h"

#include <gtest/gtest.h>
#include <miniz.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"
#include "core/io/model_parser.h"

namespace mulciber {
namespace {

using Parts = std::vector<std::pair<std::string, std::string>>;

constexpr const char* kStart =
    R"(<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
  xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06"
  xmlns:m="http://schemas.microsoft.com/3dmanufacturing/material/2015/02" )";

// A tetrahedron with corners at 0 and at 1 on each axis.
constexpr const char* kMesh =
    R"(<mesh><vertices><vertex x="0" y="0" z="0"/><vertex x="1" y="0" z="0"/>
<vertex x="0" y="+1.0e0" z="0"/><vertex x="0" y="0" z="1"/></vertices>
<triangles><triangle v1="0" v2="2" v3="1"/><triangle v1="0" v2="1" v3="3"/>
<triangle v1="1" v2="2" v3="3"/><triangle v1="2" v2="0" v3="3" paint_color="8"/></triangles></mesh>)";

std::string Model(const std::string& resources, const std::string& build,
                  const std::string& attributes = "", const std::string& metadata = "") {
  return kStart + attributes + ">" + metadata + "<resources>" + resources + "</resources><build>" +
         build + "</build></model>";
}

class ProjectReaderTest : public testing::Test {
 protected:
  void SetUp() override {
    path_ = std::filesystem::path(testing::TempDir()) /
            ("project_" +
             std::string(testing::UnitTest::GetInstance()->current_test_info()->name()) + ".3mf");
  }
  void TearDown() override { std::filesystem::remove(path_); }

  std::variant<LoadedProject, LoadError> Load(const Parts& parts) {
    mz_zip_archive zip;
    mz_zip_zero_struct(&zip);
    EXPECT_TRUE(mz_zip_writer_init_heap(&zip, 0, 0));
    for (const auto& [name, contents] : parts) {
      EXPECT_TRUE(mz_zip_writer_add_mem(&zip, name.c_str(), contents.data(), contents.size(),
                                        MZ_DEFAULT_LEVEL));
    }
    void* data = nullptr;
    std::size_t size = 0;
    EXPECT_TRUE(mz_zip_writer_finalize_heap_archive(&zip, &data, &size));
    std::ofstream(path_, std::ios::binary)
        .write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    mz_free(data);
    mz_zip_writer_end(&zip);
    return LoadProject(path_, progress_);
  }

  LoadedProject MustLoad(const Parts& parts) {
    auto result = Load(parts);
    if (const auto* error = std::get_if<LoadError>(&result)) {
      ADD_FAILURE() << "error " << static_cast<int>(error->kind) << " " << error->detail;
      return {};
    }
    return std::get<LoadedProject>(std::move(result));
  }

  LoadError MustFail(const Parts& parts) {
    auto result = Load(parts);
    if (!std::holds_alternative<LoadError>(result)) {
      ADD_FAILURE() << "was opened";
      return {};
    }
    return std::get<LoadError>(result);
  }

  LoadProgress& progress() { return progress_; }

 private:
  std::filesystem::path path_;
  LoadProgress progress_;
};

const std::string kObject = std::string("<object id=\"1\" name=\"Wedge\">") + kMesh + "</object>";

TEST_F(ProjectReaderTest, ReadsAPlainFileWithCopies) {
  const LoadedProject project =
      MustLoad({{"3D/3dmodel.model",
                 Model(kObject, R"(<item objectid="1" transform="0 1 0 -1 0 0 0 0 1 10 20 30"/>
                          <item objectid="1"/>)")}});
  ASSERT_EQ(project.scene.objects.size(), 1U);
  const Object& object = project.scene.objects[0];
  EXPECT_EQ(object.name, "Wedge");
  ASSERT_EQ(object.instances.size(), 2U);
  // Turned a quarter around z, so x becomes y, and then moved.
  EXPECT_EQ(object.instances[0].transform.TransformPoint({1, 0, 0}), (Vec3d{10, 21, 30}));
  EXPECT_EQ(object.parts.at(0).mesh->triangles().size(), 4U);
  EXPECT_FALSE(project.is_bambu_project);
  const SurfaceColorsPtr surface = object.parts[0].surface;
  ASSERT_NE(surface, nullptr);
  ASSERT_EQ(surface->painted.size(), 1U);
  EXPECT_EQ(surface->painted[0].triangle, 3U);
  EXPECT_EQ(surface->TextOf(surface->painted[0]), "8");
  EXPECT_EQ(progress().fraction, 1);
}

TEST_F(ProjectReaderTest, ConvertsUnitsToMillimeters) {
  std::string model = Model(kObject, R"(<item objectid="1" transform="1 0 0 0 1 0 0 0 1 2 0 0"/>)");
  model.replace(model.find("millimeter"), 10, "inch");
  const LoadedProject project = MustLoad({{"3D/3dmodel.model", model}});
  const Bounds bounds = project.scene.WorldBounds().value_or(Bounds{});
  EXPECT_NEAR(bounds.minimum.x, 50.8, 1e-5);
  EXPECT_NEAR(bounds.maximum.x, 76.2, 1e-5);
}

TEST_F(ProjectReaderTest, FollowsRelationshipsAndComponentsInOtherParts) {
  const std::string relationships =
      R"(<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Target="/other/root.model" Id="a"
Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>)";
  const LoadedProject project =
      MustLoad({{"_rels/.rels", relationships},
                {"other/root.model", Model(R"(<object id="7"><components>
                 <component objectid="1" p:path="/3D/a.model" transform="1 0 0 0 1 0 0 0 1 5 0 0"/>
                 <component objectid="1" p:path="/3D/a.model"/></components></object>)",
                                           R"(<item objectid="7"/>)", R"(requiredextensions="p")")},
                {"3D/a.model", Model(kObject, "")}});
  const std::vector<Part>& parts = project.scene.objects.at(0).parts;
  ASSERT_EQ(parts.size(), 2U);
  EXPECT_EQ(parts[0].mesh, parts[1].mesh);
  EXPECT_EQ(parts[0].transform.at(0, 3), 5);
  EXPECT_EQ(project.scene.objects[0].name, "Wedge");
}

TEST_F(ProjectReaderTest, ReadsColorsOfObjects) {
  const LoadedProject project = MustLoad(
      {{"3D/3dmodel.model",
        Model(std::string(R"(<basematerials id="5"><base name="a" displaycolor="#010203"/>
              <base name="b" displaycolor="#0A0B0C80"/></basematerials>
              <m:colorgroup id="6"><m:color color="#FF0000"/></m:colorgroup>
              <object id="1" pid="5" pindex="1">)") +
                  kMesh + R"(</object><object id="2" pid="6" pindex="0">)" + kMesh + "</object>",
              R"(<item objectid="1"/><item objectid="2"/>)")}});
  EXPECT_EQ(project.scene.objects.at(0).parts.at(0).color, (Color{10, 11, 12, 128}));
  EXPECT_EQ(project.scene.objects.at(1).parts.at(0).color, (Color{255, 0, 0, 255}));
}

TEST_F(ProjectReaderTest, ReadsColorsOfTriangles) {
  std::string mesh = kMesh;
  mesh.replace(mesh.find("v3=\"1\"/>"), 8, "v3=\"1\" p1=\"1\"/>");
  mesh.replace(mesh.find("v3=\"3\"/>"), 8, "v3=\"3\" pid=\"6\" p1=\"0\" p2=\"1\" p3=\"0\"/>");
  // A color that doesn't exist.
  mesh.replace(mesh.find("v3=\"3\"/>"), 8, "v3=\"3\" pid=\"6\" p1=\"9\"/>");
  const LoadedProject project = MustLoad(
      {{"3D/3dmodel.model",
        Model(R"(<basematerials id="5"><base displaycolor="#010101"/><base displaycolor="#020202"/>
              </basematerials><m:colorgroup id="6"><m:color color="#030303"/>
              <m:color color="#040404"/></m:colorgroup><object id="1" pid="5" pindex="0">)" +
                  mesh + "</object>",
              R"(<item objectid="1"/>)")}});
  const Part& part = project.scene.objects.at(0).parts.at(0);
  EXPECT_EQ(part.color, (Color{1, 1, 1, 255}));
  ASSERT_NE(part.surface, nullptr);
  ASSERT_EQ(part.surface->corners.size(), 2U);
  EXPECT_EQ(part.surface->corners[0].colors[2], (Color{2, 2, 2, 255}));
  EXPECT_EQ(part.surface->corners[1].triangle, 1U);
  EXPECT_EQ(part.surface->corners[1].colors[0], (Color{3, 3, 3, 255}));
  EXPECT_EQ(part.surface->corners[1].colors[1], (Color{4, 4, 4, 255}));
}

Parts BambuProject(const std::string& version) {
  return {
      {"3D/3dmodel.model",
       Model(kObject + std::string("<object id=\"2\">") + kMesh + "</object>" +
                 R"(<object id="3"><components><component objectid="1"/>
                    <component objectid="2"/></components></object>)",
             // Plates are 100 x 80 mm, so the second starts at x = 120, and the third at y = -96.
             R"(<item objectid="3" transform="1 0 0 0 1 0 0 0 1 130 10 0"/>
                <item objectid="3" transform="1 0 0 0 1 0 0 0 1 10 -86 0"/>)",
             "", "<metadata name=\"Application\">BambuStudio-" + version + "</metadata>")},
      {"Metadata/model_settings.config", R"(<?xml version="1.0"?><config>
<object id="3"><metadata key="name" value="模型"/><metadata key="extruder" value="2"/>
 <part id="1" subtype="normal_part"><metadata key="name" value="body"/></part>
 <part id="2" subtype="negative_part"><metadata key="extruder" value="1"/></part></object>
<plate><metadata key="plater_name" value="first"/></plate>
<plate><metadata key="plater_name" value=""/><model_instance>
 <metadata key="object_id" value="3"/><metadata key="instance_id" value="0"/>
</model_instance></plate><plate/></config>)"},
      {"Metadata/project_settings.config",
       R"({"filament_colour": ["#112233", "#445566"],
           "printable_area": ["0x0", "100x0", "100x80", "0x80"], "other": 1})"}};
}

TEST_F(ProjectReaderTest, ALonePartHasTheFilamentOfItsObject) {
  // As Bambu Studio does it. With no filament for the object, that is the first.
  for (const auto& [setting, expected] :
       {std::pair(R"(<metadata key="extruder" value="2"/>)", 1U), std::pair("", 0U)}) {
    Parts parts = BambuProject("02.07.01.02");
    parts[0].second = Model(std::string("<object id=\"2\">") + kMesh + "</object>" +
                                R"(<object id="3"><components><component objectid="2"/>
                                   </components></object>)",
                            R"(<item objectid="3"/>)", "",
                            "<metadata name=\"Application\">BambuStudio-02.07.01.02</metadata>");
    parts[1].second = std::string(R"(<config><object id="3">)") + setting +
                      R"(<part id="2"><metadata key="extruder" value=")" +
                      (expected == 0 ? "2" : "1") + R"("/></part></object></config>)";
    EXPECT_EQ(MustLoad(parts).scene.objects.at(0).parts.at(0).filament, expected);
  }
}

TEST_F(ProjectReaderTest, ReadsABambuProject) {
  const LoadedProject project = MustLoad(BambuProject("02.07.01.02"));
  EXPECT_TRUE(project.is_bambu_project);
  EXPECT_FALSE(project.is_from_newer_version);
  const Scene& scene = project.scene;
  EXPECT_EQ(scene.bed.width_mm, 100);
  EXPECT_EQ(scene.bed.depth_mm, 80);
  ASSERT_EQ(scene.plates.size(), 3U);
  EXPECT_EQ(scene.plates[0].name, "first");

  const Object& object = scene.objects.at(0);
  EXPECT_EQ(object.name, "模型");
  EXPECT_EQ(object.parts.at(0).name, "body");
  EXPECT_EQ(object.parts.at(0).role, PartRole::kNormal);
  EXPECT_EQ(scene.PartColor(object.parts.at(0)), (Color{0x44, 0x55, 0x66, 255}));
  EXPECT_EQ(object.parts.at(1).role, PartRole::kNegative);
  EXPECT_EQ(scene.PartColor(object.parts.at(1)), (Color{0x11, 0x22, 0x33, 255}));

  // The first copy's plate is listed. The second's comes from where it is.
  EXPECT_EQ(object.instances.at(0).plate, 1U);
  EXPECT_NEAR(object.instances.at(0).transform.at(0, 3), 10, 1e-9);
  EXPECT_EQ(object.instances.at(1).plate, 2U);
  EXPECT_NEAR(object.instances.at(1).transform.at(1, 3), 10, 1e-9);
}

TEST_F(ProjectReaderTest, ReadsThePlateOfThePrinter) {
  Parts parts = BambuProject("02.07.01.02");
  parts.back().second =
      R"({"printable_area": ["0x0", "256x0", "256x256", "0x256"], "printable_height": "250",
          "bed_exclude_area": ["0x0", "18x0", "18x28", "0x28"]})";
  const Bed square = MustLoad(parts).scene.bed;
  EXPECT_EQ(square.height_mm, 250);
  EXPECT_FALSE(square.is_round);
  EXPECT_EQ(square.blocked, (std::vector<Bounds>{{{0, 0, 0}, {18, 28, 0}}}));

  parts.back().second =
      R"({"printable_area": ["200x100", "170.71x170.71", "100x200", "29.29x170.71",
                             "0x100", "29.29x29.29", "100x0", "170.71x29.29"]})";
  const Bed round = MustLoad(parts).scene.bed;
  EXPECT_TRUE(round.is_round);
  EXPECT_EQ(round.width_mm, 200);
  EXPECT_TRUE(round.blocked.empty());
}

TEST_F(ProjectReaderTest, OpensAProjectFromANewerVersionAndSaysSo) {
  EXPECT_TRUE(MustLoad(BambuProject("02.99.00.00")).is_from_newer_version);
  EXPECT_TRUE(MustLoad(BambuProject("next")).is_from_newer_version);
  EXPECT_FALSE(MustLoad(BambuProject("01.09.00.00")).is_from_newer_version);
}

TEST_F(ProjectReaderTest, ShowsShapesWhenTheProjectSettingsAreOdd) {
  Parts parts = BambuProject("02.07.01.02");
  for (const char* settings :
       {"", "[]", "{", R"({"printable_area": ["axb", 5], "filament_colour": 3})",
        R"({"printable_area": ["0x0", "1e300x1e300"]})"}) {
    parts[2].second = settings;
    const LoadedProject project = MustLoad(parts);
    EXPECT_EQ(project.scene.bed.width_mm, 256) << settings;
    EXPECT_FALSE(project.scene.PartColor(project.scene.objects.at(0).parts.at(0)).has_value());
  }
}

TEST_F(ProjectReaderTest, SaysWhyAFileCannotBeOpened) {
  using Kind = LoadError::Kind;
  EXPECT_EQ(MustFail({{"readme.txt", "x"}}).kind, Kind::kNoModel);
  EXPECT_EQ(MustFail({{"3D/3dmodel.model", Model("", "")}}).kind, Kind::kNothingToShow);
  EXPECT_EQ(MustFail({{"3D/3dmodel.model", Model("", "")}, {"Metadata/plate_1.gcode", "G1"}}).kind,
            Kind::kOnlySliced);
  EXPECT_EQ(
      MustFail(
          {{"3D/3dmodel.model",
            Model("", "",
                  R"(xmlns:s="http://schemas.microsoft.com/3dmanufacturing/securecontent/2019/04"
                                requiredextensions="s")")}})
          .kind,
      Kind::kEncrypted);
  EXPECT_EQ(
      MustFail({{"3D/3dmodel.model",
                 Model("", "", R"(xmlns:b="http://example.com/beams" requiredextensions="p b")")}}),
      (LoadError{Kind::kUnsupportedExtension, "http://example.com/beams"}));
}

TEST_F(ProjectReaderTest, NamesTheDamagedPart) {
  const LoadError damaged{LoadError::Kind::kDamaged, "3D/3dmodel.model"};
  const auto fail = [this](const std::string& resources, const std::string& build) {
    return MustFail({{"3D/3dmodel.model", Model(resources, build)}});
  };
  EXPECT_EQ(MustFail({{"3D/3dmodel.model", "<model>"}}), damaged);
  EXPECT_EQ(fail(kObject, R"(<item objectid="9"/>)"), damaged);
  EXPECT_EQ(fail(kObject, R"(<item objectid="1" transform="1 2 3"/>)"), damaged);
  EXPECT_EQ(fail(kObject + kObject, R"(<item objectid="1"/>)"), damaged);
  std::string bad_index = kObject;
  bad_index.replace(bad_index.find("v3=\"1\""), 6, "v3=\"4\"");
  EXPECT_EQ(fail(bad_index, R"(<item objectid="1"/>)"), damaged);
  std::string bad_number = kObject;
  bad_number.replace(bad_number.find("x=\"1\""), 5, "x=\"nan\"");
  EXPECT_EQ(fail(bad_number, R"(<item objectid="1"/>)"), damaged);
}

TEST_F(ProjectReaderTest, RefusesObjectsThatContainThemselvesOrMultiplyWithoutEnd) {
  EXPECT_EQ(MustFail({{"3D/3dmodel.model",
                       Model(R"(<object id="1"><components><component objectid="1"/></components>
                                </object>)",
                             R"(<item objectid="1"/>)")}})
                .kind,
            LoadError::Kind::kDamaged);
  // Each object holds the one before ten times.
  std::string resources = kObject;
  for (int id = 2; id < 20; ++id) {
    resources += "<object id=\"" + std::to_string(id) + "\"><components>";
    for (int i = 0; i < 10; ++i) {
      resources += "<component objectid=\"" + std::to_string(id - 1) + "\"/>";
    }
    resources += "</components></object>";
  }
  EXPECT_EQ(MustFail({{"3D/3dmodel.model", Model(resources, R"(<item objectid="19"/>)")}}).kind,
            LoadError::Kind::kTooLarge);
}

TEST_F(ProjectReaderTest, RefusesDocumentTypesSoNothingOutsideIsRead) {
  std::string model = Model(kObject, R"(<item objectid="1"/>)");
  model.insert(model.find("<model"),
               R"(<!DOCTYPE model [<!ENTITY e SYSTEM "file:///etc/passwd">]>)");
  EXPECT_EQ(MustFail({{"3D/3dmodel.model", model}}).kind, LoadError::Kind::kDamaged);
}

TEST_F(ProjectReaderTest, StopsWhenCanceled) {
  progress().canceled = true;
  EXPECT_EQ(MustFail({{"3D/3dmodel.model", Model(kObject, R"(<item objectid="1"/>)")}}).kind,
            LoadError::Kind::kCanceled);
}

TEST_F(ProjectReaderTest, SurvivesModelsThatWereCutOffOrChanged) {
  const Parts whole = BambuProject("02.07.01.02");
  // Passes if nothing crashes. The sanitizers find reads outside a buffer.
  for (std::size_t part = 0; part < whole.size(); ++part) {
    for (std::size_t i = 0; i < whole[part].second.size(); i += 3) {
      Parts parts = whole;
      parts[part].second.resize(i);
      static_cast<void>(Load(parts));
      parts = whole;
      parts[part].second[i] = static_cast<char>(parts[part].second[i] ^ 0x11);
      static_cast<void>(Load(parts));
    }
  }
}

TEST(SamplesTest, TheAnvilOpensAsTwoSolidPartsInTwoColors) {
  LoadProgress progress;
  auto result = LoadProject(std::filesystem::path(SAMPLES_DIR) / "anvil.3mf", progress);
  ASSERT_TRUE(std::holds_alternative<LoadedProject>(result));
  const LoadedProject project = std::get<LoadedProject>(std::move(result));
  ASSERT_EQ(project.scene.objects.size(), 1U);
  const std::vector<Part>& parts = project.scene.objects[0].parts;
  ASSERT_EQ(parts.size(), 2U);
  for (const Part& part : parts) {
    EXPECT_TRUE(CheckMesh(*part.mesh).is_solid()) << part.name;
    const auto crossings = FindCrossings(*part.mesh);
    ASSERT_TRUE(crossings.has_value());
    EXPECT_TRUE(crossings->lines.empty()) << part.name;
  }
  EXPECT_NE(project.scene.PartColor(parts[0]), project.scene.PartColor(parts[1]));
}

TEST(ParseColorTest, AcceptsOnlyFullColors) {
  EXPECT_EQ(ParseColor("#0080c0"), (Color{0, 128, 192, 255}));
  for (const char* text : {"", "#", "0080C0", "#0080C", "#0080CG", "#0080C0F"}) {
    EXPECT_FALSE(ParseColor(text).has_value()) << text;
  }
}

}  // namespace
}  // namespace mulciber
