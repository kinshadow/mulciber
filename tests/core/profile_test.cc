#include "core/profile/profile.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#ifdef __linux__
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#endif

namespace mulciber {
namespace {

namespace fs = std::filesystem;

class ProfileTest : public testing::Test {
 protected:
  void SetUp() override {
    folder_ =
        fs::absolute(testing::TempDir()) /
        ("profile_" + std::string(testing::UnitTest::GetInstance()->current_test_info()->name()));
    fs::remove_all(folder_);
    fs::create_directories(folder_);
  }
  void TearDown() override { fs::remove_all(folder_); }

  void Write(std::string_view contents) const {
    std::ofstream(path(), std::ios::binary) << contents;
  }
  // Puts `contents` inside the root.
  void WriteProfile(const std::string& contents) const {
    Write("<mulciberProfile version=\"1\">" + contents + "</mulciberProfile>");
  }

  static std::string Read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
  }

  Profile MustOpen() const {
    const auto result = OpenProfile(path());
    EXPECT_TRUE(std::holds_alternative<Profile>(result));
    const auto* profile = std::get_if<Profile>(&result);
    return profile != nullptr ? *profile : Profile{};
  }
  Profile MustSave(const Settings& before, const Settings& after) const {
    const auto result = SaveProfile(path(), before, after);
    EXPECT_TRUE(std::holds_alternative<Profile>(result));
    const auto* profile = std::get_if<Profile>(&result);
    return profile != nullptr ? *profile : Profile{};
  }

  const fs::path& folder() const { return folder_; }
  fs::path path() const { return folder_ / "profile.xml"; }
  fs::path backup() const { return folder_ / "profile.xml.bak"; }

 private:
  fs::path folder_;
};

// Nothing has its default.
Settings AllChanged() {
  return {
      .appearance = Appearance::kDark,
      .units = LengthUnit::kInches,
      .show_faults = false,
      .show_dimensions = false,
      .show_cube = false,
      .show_tool_names = false,
      .show_tooltips = false,
      .list_width = {345},
      .view_style = ViewStyle::kWireframe,
      .shading = Shading::kSmooth,
      .projection = Projection::kOrthographic,
      .overhang_angle = {42.5},
      .thin_wall = {1.25},
      .undo_memory_mib = 256,
      .repair = {.memory_limit = {4096},
                 .warn_about_memory = false,
                 .show_progress = false,
                 .scripts = {{"My \"scans\"",
                              {{"stitch", {{"distance", 0.05}}, 1},
                               {"fill_holes", {{"is_curved", 1}, {"largest", 40.5}}, 2},
                               {"from_the_future"}}}}},
      .snap_distance_mm = {0.5},
      .snap_angle_degrees = {0},
      .controls = {.orbit_center = OrbitCenter::kPointer,
                   .orbit_speed = 1.25,
                   .pan_speed = 0.5,
                   .zoom_speed = 2,
                   .reverse_orbit_horizontal = true,
                   .reverse_orbit_vertical = true,
                   .reverse_pan = true,
                   .reverse_zoom = true,
                   .scroll_means = ScrollMeans::kTrackpad,
                   .inputs = {{"camera.pan", {"Alt+Left+Drag", "Middle+Drag"}},
                              {"view.isometric", {}}}},
      .updates = {.check = CheckForUpdates::kNo,
                  .channel = UpdateChannel::kStable,
                  .download = true,
                  .skipped_version = "0.2.0"},
      .plugins = {.enabled = {{"io.github.example.foo", false}},
                  .to_open = {{"ply", "io.github.example.bar"}},
                  .to_export = {{"stl", "io.github.example.bar"}}},
      .plates = {.default_bed = {180, 170.5, 160, true, {}},
                 .own_beds = {{"Größe \"1\"", {300, 200, 100, false, {{{1, 2, 0}, {31, 42, 0}}}}}},
                 .margin = {2.5},
                 .gap = {0},
                 .add_plates = false,
                 .show_grid = false,
                 .grid_step = {25},
                 .show_names = false,
                 .show_size = false,
                 .show_height = true,
                 .color = {"#1a2b3c"}},
      .view_mode = ViewMode::kDesign,
      .ground = {.show_grid = false,
                 .show_axes = false,
                 .show_labels = false,
                 .show_origin = false,
                 .step = {2.5},
                 .show_front_grid = true,
                 .show_side_grid = true,
                 .origin = GroundOrigin::kMiddle},
      .colors = {{"#1a2b3c", "#ffffff"}},
      .view_colors =
          {.light = {CustomColor{"#101020"}, CustomColor{"#111020"}, CustomColor{"#121020"},
                     CustomColor{"#131020"}, CustomColor{"#141020"}, CustomColor{"#151020"},
                     CustomColor{"#161020"}, CustomColor{"#171020"}, CustomColor{"#181020"},
                     CustomColor{"#191020"}, CustomColor{"#1a1020"}, CustomColor{"#1b1020"},
                     CustomColor{"#1c1020"}, CustomColor{"#1d1020"}, CustomColor{"#1e1020"}},
           .dark = {CustomColor{"#10f0e0"}, CustomColor{"#11f0e0"}, CustomColor{"#12f0e0"},
                    CustomColor{"#13f0e0"}, CustomColor{"#14f0e0"}, CustomColor{"#15f0e0"},
                    CustomColor{"#16f0e0"}, CustomColor{"#17f0e0"}, CustomColor{"#18f0e0"},
                    CustomColor{"#19f0e0"}, CustomColor{"#1af0e0"}, CustomColor{"#1bf0e0"},
                    CustomColor{"#1cf0e0"}, CustomColor{"#1df0e0"}, CustomColor{"#1ef0e0"}}},
      .snaps_to_objects = false,
      .snaps_to_grid = true,
      .cutting = {.keeps_painting = false, .surfaces = CutSurfaces::kFilament, .filament = {3}},
      .hole_allowance = {0.35},
      .slicer = {.use = {"custom"},
                 .own_name = {"Mein Slicer"},
                 .commands = {{{"linux", "cura"}, {.line = {}, .file = SlicerFile::kProject}},
                              {{"windows", "custom"},
                               {.line = "\"C:\\Programme\\Slicer é\\slicer.exe\" {file}",
                                .file = SlicerFile::kStl}}}}};
}

TEST_F(ProfileTest, AListWithSomethingElseThanColorsIsNotUsed) {
  for (const char* const list : {"red", "#12345", "#123456  #123456", "#123456,#123456"}) {
    std::ofstream(path()) << R"(<mulciberProfile version="1"><colors list=")" << list
                          << R"("/></mulciberProfile>)";
    const Profile profile = MustOpen();
    EXPECT_TRUE(profile.settings.colors.colors.empty()) << list;
    EXPECT_EQ(profile.notes.size(), 1U) << list;
  }
}

TEST_F(ProfileTest, ANewProfileHasTheDefaults) {
  EXPECT_EQ(MustOpen().settings, Settings{});
  EXPECT_TRUE(fs::exists(path()));
  EXPECT_EQ(MustOpen().settings, Settings{});
}

// The same on every system. Later versions must still read this file (CF9).
TEST_F(ProfileTest, WritesAndReadsVersionOneExactly) {
  const std::string expected = Read(fs::path(TEST_DATA_DIR) / "profile_v1.xml");
  ASSERT_FALSE(expected.empty());
  const Settings defaults = MustOpen().settings;
  EXPECT_EQ(MustSave(defaults, AllChanged()).settings, AllChanged());
  EXPECT_EQ(Read(path()), expected);
  EXPECT_EQ(MustOpen().settings, AllChanged());
}

TEST_F(ProfileTest, ChangingEverythingBackGivesTheDefaults) {
  const Settings defaults = MustOpen().settings;
  MustSave(defaults, AllChanged());
  MustSave(AllChanged(), defaults);
  EXPECT_EQ(MustOpen().settings, defaults);
}

TEST_F(ProfileTest, KeepsWhatItDoesNotKnow) {
  WriteProfile(R"(<!-- mine --><general appearance="light" units="mm"/><future><deep a="1"/>
</future><controls><action id="tool.of.a.plugin"><input>Ctrl+K</input></action></controls>)");
  Settings changed = MustOpen().settings;
  EXPECT_EQ(changed.appearance, Appearance::kLight);
  changed.show_faults = false;
  MustSave(MustOpen().settings, changed);
  const std::string text = Read(path());
  for (const char* kept :
       {"<!-- mine -->", "units=\"mm\"", "<deep a=\"1\" />", "tool.of.a.plugin",
        "<input>Ctrl+K</input>", "appearance=\"light\"", "showFaults=\"false\""}) {
    EXPECT_NE(text.find(kept), std::string::npos) << kept;
  }
}

// Until 0.2.0, only the path of a program could be chosen.
TEST_F(ProfileTest, ReadsThePathOfASlicerAsACommandLine) {
  WriteProfile(R"(<slicer><path os="windows">C:\My Slicer\a.exe</path>
<path os="linux">/bin/b</path></slicer>)");
  const Settings read = MustOpen().settings;
  EXPECT_EQ(read.slicer.use.text, "");
  const auto& commands = read.slicer.commands;
  ASSERT_EQ(commands.size(), 2U);
  EXPECT_EQ(commands.at({"windows", kOwnSlicer}).line, "\"C:\\My Slicer\\a.exe\" {file}");
  EXPECT_EQ(commands.at({"linux", kOwnSlicer}), SlicerCommand{"/bin/b {file}"});

  // The one that changes is written in the new way, and the other one stays.
  Settings changed = read;
  changed.slicer.commands.at({"linux", kOwnSlicer}).file = SlicerFile::kStl;
  EXPECT_EQ(MustSave(read, changed).settings, changed);
  EXPECT_EQ(MustOpen().settings, changed);
  EXPECT_NE(Read(path()).find("<path os=\"windows\">"), std::string::npos);
  EXPECT_EQ(Read(path()).find("<path os=\"linux\">"), std::string::npos);
  MustSave(changed, Settings{});
  EXPECT_EQ(MustOpen().settings, Settings{});
}

TEST_F(ProfileTest, WrongSlicersAreLeftOutWithANote) {
  WriteProfile(
      R"(<slicer use="Not An ID"><command os="linux" slicer="cura" send="fax">/bin/x {file}</command>
<command os="linux">/bin/y {file}</command><command os="future" slicer="next" send="3mf"/></slicer>)");
  const Profile profile = MustOpen();
  EXPECT_EQ(profile.settings.slicer.use.text, "");
  EXPECT_EQ(profile.settings.slicer.commands,
            (decltype(SlicerSettings::commands){{{"future", "next"}, {{}, SlicerFile::kPlain3mf}},
                                                {{"linux", "cura"}, {"/bin/x {file}"}}}));
  EXPECT_EQ(profile.notes.size(), 3U);
}

TEST_F(ProfileTest, WrongScriptsAreLeftOutWithANote) {
  WriteProfile(R"(<repair>
<script name="good"><step operation="stitch" distance="0.5"/></script>
<script name="no steps"/>
<script name="no number"><step operation="stitch" distance="far"/></script>
<script name="no operation"><step/></script>
<script name="odd operation"><step operation="../x"/></script>
<script><step operation="stitch"/></script></repair>)");
  const Profile profile = MustOpen();
  Settings expected;
  expected.repair.scripts = {{"good", {{"stitch", {{"distance", 0.5}}}}}};
  EXPECT_EQ(profile.settings, expected);
  EXPECT_EQ(profile.notes, (std::vector<ProfileNote>{{"repair/script", "no steps"},
                                                     {"repair/script", "no number"},
                                                     {"repair/script", "no operation"},
                                                     {"repair/script", "odd operation"},
                                                     {"repair/script", ""}}));
}

TEST_F(ProfileTest, SharesRepairScriptsAlone) {
  ASSERT_TRUE(ExportProfile(path(), AllChanged(), {ProfileSection::kRepairScripts}));
  EXPECT_EQ(Read(path()).find("memoryLimitMiB"), std::string::npos);
  const auto read = ReadProfileToImport(path());
  const auto* imported = std::get_if<ImportedProfile>(&read);
  ASSERT_NE(imported, nullptr);
  EXPECT_EQ(imported->sections, ProfileSections{ProfileSection::kRepairScripts});
  Settings current;
  current.repair.scripts = {{"mine", {{"wrap"}}}};
  EXPECT_EQ(ImportInto(current, *imported, false).repair.scripts.size(), 2U);
  EXPECT_EQ(ImportInto(current, *imported, true).repair.scripts, AllChanged().repair.scripts);
}

TEST_F(ProfileTest, WrongPlatesAreLeftOutWithANote) {
  WriteProfile(R"(<plates margin="-1" gridStep="0" color="red">
<default width="5" depth="200" height="200"/>
<plate name="good" width="200" depth="200" height="200"/>
<plate name="odd" width="200" depth="200" height="200" round="maybe"/>
<plate width="200" depth="200" height="200"/></plates>)");
  const Profile profile = MustOpen();
  Settings expected;
  expected.plates.own_beds = {{"good", {200, 200, 200}}};
  EXPECT_EQ(profile.settings, expected);
  EXPECT_EQ(profile.notes, (std::vector<ProfileNote>{{"plates margin", "-1"},
                                                     {"plates gridStep", "0"},
                                                     {"plates color", "red"},
                                                     {"plates/default", ""},
                                                     {"plates/plate", "odd"},
                                                     {"plates/plate", ""}}));
}

TEST_F(ProfileTest, WrongValuesBecomeDefaultsWithANoteAndStayInTheFile) {
  WriteProfile(R"(<general appearance="pink"/><controls>
<orbit speed="fast"/><pan speed="1e9"/><zoom speed="nan"/>
<action id="camera.pan"><input>Space+Drag</input></action>
<action id="camera.zoom"><input>nonsense words</input><input>wheel</input></action>
</controls>)");
  const Profile profile = MustOpen();
  Settings expected;
  expected.controls.inputs = {{"camera.zoom", {"Wheel"}}};
  EXPECT_EQ(profile.settings, expected);
  EXPECT_EQ(profile.notes,
            (std::vector<ProfileNote>{{"general appearance", "pink"},
                                      {"controls/orbit speed", "fast"},
                                      {"controls/pan speed", "1e9"},
                                      {"controls/zoom speed", "nan"},
                                      {"controls/action camera.pan", "Space+Drag"},
                                      {"controls/action camera.zoom", "nonsense words"}}));
  Settings changed = profile.settings;
  changed.show_faults = false;
  MustSave(profile.settings, changed);
  EXPECT_NE(Read(path()).find("pink"), std::string::npos);
}

TEST_F(ProfileTest, SavingKeepsWhatAnotherWindowChanged) {
  const Settings start = MustOpen().settings;
  Settings other = start;
  other.appearance = Appearance::kDark;
  other.controls.inputs["view.top"] = {"T"};
  MustSave(start, other);

  Settings mine = start;
  mine.controls.zoom_speed = 3;
  mine.controls.inputs["view.front"] = {"F"};
  const Settings result = MustSave(start, mine).settings;
  EXPECT_EQ(result.appearance, Appearance::kDark);
  EXPECT_EQ(result.controls.zoom_speed, 3);
  EXPECT_EQ(result.controls.inputs, (CustomInputs{{"view.front", {"F"}}, {"view.top", {"T"}}}));
}

TEST_F(ProfileTest, KeepsOneEarlierCopyAndUsesItIfTheFileIsDamaged) {
  Settings first = MustOpen().settings;
  first.appearance = Appearance::kDark;
  MustSave({}, first);
  Settings second = first;
  second.show_faults = false;
  const std::string before = Read(path());
  MustSave(first, second);
  EXPECT_EQ(Read(backup()), before);

  Write("<mulciberProfile version=\"1\"><general app");
  const Profile profile = MustOpen();
  EXPECT_TRUE(profile.was_damaged);
  EXPECT_EQ(profile.settings, first);
  ASSERT_TRUE(profile.damaged_file.has_value());
  EXPECT_EQ(Read(profile.damaged_file.value_or("")), "<mulciberProfile version=\"1\"><general app");
  // The next start is like any other.
  EXPECT_FALSE(MustOpen().was_damaged);
  EXPECT_EQ(MustOpen().settings, first);

  // An older damaged file is kept too.
  Write("again");
  EXPECT_NE(MustOpen().damaged_file, profile.damaged_file);
}

TEST_F(ProfileTest, DamageWhileRunningLosesNothing) {
  Settings first = MustOpen().settings;
  first.appearance = Appearance::kDark;
  MustSave({}, first);
  Settings second = first;
  second.show_faults = false;
  Write("");
  const Profile saved = MustSave(first, second);
  EXPECT_TRUE(saved.was_damaged);
  EXPECT_EQ(saved.settings, second);
  // Also if the file was deleted.
  fs::remove(path());
  EXPECT_EQ(MustSave(second, AllChanged()).settings, AllChanged());
}

TEST_F(ProfileTest, DeletingTheFileIsANewStart) {
  MustSave(MustOpen().settings, AllChanged());
  MustSave(AllChanged(), AllChanged());
  fs::remove(path());
  EXPECT_EQ(MustOpen().settings, Settings{});
}

TEST_F(ProfileTest, RefusesDocumentTypesAndOtherFiles) {
  for (const char* contents :
       {"<!DOCTYPE mulciberProfile [<!ENTITY a \"b\">]><mulciberProfile version=\"1\"/>",
        "<somethingElse/>", "", "\x00\xFF\x01", "<a>"}) {
    Write(contents);
    EXPECT_TRUE(MustOpen().was_damaged) << contents;
  }
}

TEST_F(ProfileTest, SurvivesEveryKindOfDamage) {
  const std::string good = Read(fs::path(TEST_DATA_DIR) / "profile_v1.xml");
  for (std::size_t i = 0; i < good.size(); i += 3) {
    std::string changed = good;
    changed[i] = static_cast<char>(changed[i] ^ 0x55);
    for (const std::string& text : {changed, good.substr(0, i)}) {
      Write(text);
      EXPECT_TRUE(std::holds_alternative<Profile>(OpenProfile(path())));
    }
    fs::remove_all(folder());
    fs::create_directories(folder());
  }
}

TEST_F(ProfileTest, AReadOnlyFileCanBeUsedButNotChanged) {
  WriteProfile("<general appearance=\"dark\"/>");
  const std::string before = Read(path());
  fs::permissions(path(), fs::perms::owner_read);
  const Profile profile = MustOpen();
  EXPECT_TRUE(profile.is_read_only);
  EXPECT_EQ(profile.settings.appearance, Appearance::kDark);
  const auto saved = SaveProfile(path(), profile.settings, AllChanged());
  EXPECT_EQ(std::get<ProfileError>(saved), ProfileError::kCannotWrite);
  EXPECT_EQ(Read(path()), before);

  // Damaged, and can't be moved away.
  fs::permissions(path(), fs::perms::owner_all);
  Write("damaged");
  fs::permissions(path(), fs::perms::owner_read);
  const Profile damaged = MustOpen();
  EXPECT_TRUE(damaged.was_damaged);
  EXPECT_TRUE(damaged.is_read_only);
  EXPECT_EQ(Read(path()), "damaged");
  fs::permissions(path(), fs::perms::owner_all);
}

TEST_F(ProfileTest, TheCommandLineWinsThenTheEnvironment) {
  const fs::path a = folder() / "a.xml";
  const fs::path b = folder() / "b.xml";
  const fs::path standard = folder() / "new" / "standard";
  ProfileLocation found = FindProfile({a, b, standard});
  EXPECT_EQ(found.path, a);
  EXPECT_EQ(found.source, ProfileSource::kCommandLine);
  EXPECT_FALSE(found.error.has_value());
  found = FindProfile({std::nullopt, b, standard});
  EXPECT_EQ(found.path, b);
  EXPECT_EQ(found.source, ProfileSource::kEnvironment);
  // Not touched as long as another place is given.
  EXPECT_FALSE(fs::exists(standard));

  found = FindProfile({std::nullopt, fs::path(), standard});
  EXPECT_EQ(found.path, standard / "profile.xml");
  EXPECT_EQ(found.source, ProfileSource::kStandard);
  EXPECT_TRUE(fs::exists(standard));
  EXPECT_TRUE(std::holds_alternative<Profile>(OpenProfile(found.path)));

  EXPECT_EQ(FindProfile({folder(), std::nullopt, standard}).path, path());
}

TEST_F(ProfileTest, APlaceThatCannotBeUsedIsAnErrorAndNotAnotherPlace) {
  const fs::path missing = folder() / "unplugged" / "profile.xml";
  ProfileLocation found = FindProfile({missing, folder() / "b.xml", folder()});
  EXPECT_EQ(found.error, ProfileError::kNotReachable);
  EXPECT_EQ(found.path, missing);
  found = FindProfile({"relative.xml", std::nullopt, folder()});
  EXPECT_EQ(found.error, ProfileError::kRelativePath);
  EXPECT_FALSE(fs::exists(missing.parent_path()));
  EXPECT_EQ(std::get<ProfileError>(OpenProfile(missing)), ProfileError::kCannotWrite);
}

TEST_F(ProfileTest, AnExportedProfileGivesTheSameSettingsElsewhere) {
  const fs::path file = folder() / "exported é.xml";
  for (const Settings& exported : {AllChanged(), Settings{}}) {
    const Settings other = exported == Settings{} ? AllChanged() : Settings{};
    ASSERT_TRUE(ExportProfile(file, exported, AllProfileSections()));
    const auto read = ReadProfileToImport(file);
    const auto* imported = std::get_if<ImportedProfile>(&read);
    ASSERT_NE(imported, nullptr);
    EXPECT_EQ(imported->sections, AllProfileSections());
    EXPECT_TRUE(imported->notes.empty());
    EXPECT_EQ(ImportInto(other, *imported, true), exported);
  }
  // It can also be used as the profile itself.
  ASSERT_TRUE(ExportProfile(path(), AllChanged(), AllProfileSections()));
  EXPECT_EQ(MustOpen().settings, AllChanged());
}

TEST_F(ProfileTest, ExportsAndImportsOnlySomeSections) {
  ASSERT_TRUE(
      ExportProfile(path(), AllChanged(), {ProfileSection::kInputs, ProfileSection::kSnapping}));
  const std::string text = Read(path());
  EXPECT_NE(text.find("<snapping"), std::string::npos);
  for (const char* left_out : {"<general", "<view", "<orbit", "<slicer"}) {
    EXPECT_EQ(text.find(left_out), std::string::npos) << left_out;
  }
  const auto read = ReadProfileToImport(path());
  const auto* imported = std::get_if<ImportedProfile>(&read);
  ASSERT_NE(imported, nullptr);
  EXPECT_EQ(imported->sections,
            (ProfileSections{ProfileSection::kInputs, ProfileSection::kSnapping}));
  Settings expected;
  expected.controls.inputs = AllChanged().controls.inputs;
  expected.snap_distance_mm = AllChanged().snap_distance_mm;
  expected.snap_angle_degrees = AllChanged().snap_angle_degrees;
  expected.snaps_to_objects = AllChanged().snaps_to_objects;
  expected.snaps_to_grid = AllChanged().snaps_to_grid;
  EXPECT_EQ(ImportInto({}, *imported, true), expected);
}

TEST_F(ProfileTest, ImportingCanLeaveAloneWhatTheFileDoesNotMention) {
  WriteProfile(R"(<general appearance="light"/><controls>
<action id="view.front"><input>F</input></action></controls>)");
  const auto read = ReadProfileToImport(path());
  const auto* imported = std::get_if<ImportedProfile>(&read);
  ASSERT_NE(imported, nullptr);
  Settings current;
  current.units = LengthUnit::kInches;
  current.show_cube = false;
  current.controls.inputs = {{"view.top", {"F", "T"}}, {"view.back", {"B"}}};

  const Settings added = ImportInto(current, *imported, false);
  EXPECT_EQ(added.appearance, Appearance::kLight);
  EXPECT_EQ(added.units, LengthUnit::kInches);
  // The input went from one action to the other.
  EXPECT_EQ(added.controls.inputs,
            (CustomInputs{{"view.back", {"B"}}, {"view.front", {"F"}}, {"view.top", {"T"}}}));

  const Settings replaced = ImportInto(current, *imported, true);
  EXPECT_EQ(replaced.units, LengthUnit::kMillimeters);
  EXPECT_EQ(replaced.controls.inputs, (CustomInputs{{"view.front", {"F"}}}));
  // The file has nothing about the view.
  EXPECT_FALSE(replaced.show_cube);
}

TEST_F(ProfileTest, ImportingRefusesOtherFilesAndLeavesThemAlone) {
  for (const char* contents : {"", "<somethingElse/>", "<mulciberProfile", "solid box"}) {
    Write(contents);
    const auto read = ReadProfileToImport(path());
    ASSERT_TRUE(std::holds_alternative<ProfileError>(read)) << contents;
    EXPECT_EQ(std::get<ProfileError>(read), ProfileError::kNotAProfile);
    EXPECT_EQ(Read(path()), contents);
  }
  EXPECT_EQ(std::get<ProfileError>(ReadProfileToImport(folder() / "missing.xml")),
            ProfileError::kCannotRead);
}

TEST_F(ProfileTest, TellsWhatIsDifferent) {
  EXPECT_TRUE(Differences(AllChanged(), AllChanged()).empty());
  Settings changed;
  changed.controls.zoom_speed = 2;
  changed.controls.inputs = {{"view.front", {"2"}}};
  changed.slicer.use = {"orcaslicer"};
  changed.slicer.commands = {{{"linux", "custom"}, {"/bin/slicer {file}", SlicerFile::kStl}}};
  changed.plugins.enabled = {{"a.b", false}};
  changed.plugins.to_open = {{"ply", "a.c"}};
  changed.repair.scripts = {{"Mine", {{"stitch", {{"distance", 0.05}}}, {"wrap"}}}};
  // 2 was the default of another view, which loses it.
  EXPECT_EQ(
      Differences({}, changed),
      (std::vector<SettingChange>{
          {ProfileSection::kMovement, "controls/zoom/speed", {"1"}, {"2"}},
          {ProfileSection::kSlicer, "slicer/use", {""}, {"orcaslicer"}},
          {ProfileSection::kInputs, "view.front", {"1"}, {"2"}},
          {ProfileSection::kInputs, "view.right", {"2"}, {}},
          {ProfileSection::kPlugins, "plugin/a.b", {}, {"false"}},
          {ProfileSection::kPlugins, "open/ply", {}, {"a.c"}},
          {ProfileSection::kRepairScripts, "script/Mine", {}, {"stitch distance=0.05", "wrap"}},
          {ProfileSection::kSlicer, "slicer/linux/custom", {}, {"/bin/slicer {file}", "stl"}}}));
}

TEST_F(ProfileTest, ToolsOfPluginsHaveInputsToo) {
  const std::string tool = "plugin:a.b:drill";
  Settings changed;
  changed.controls.inputs = {{tool, {"Ctrl+J"}}};
  EXPECT_EQ(Differences({}, changed),
            (std::vector<SettingChange>{{ProfileSection::kInputs, tool, {}, {"Ctrl+J"}}}));
  Settings other;
  other.show_faults = false;
  EXPECT_EQ(Merge({}, changed, other).controls.inputs, changed.controls.inputs);
}

TEST_F(ProfileTest, MergingKeepsTheChangesOfBothSides) {
  Settings base;
  base.controls.inputs = {{"view.front", {"F"}}, {"view.top", {"T"}}};
  Settings mine = base;
  mine.appearance = Appearance::kDark;
  mine.controls.inputs.erase("view.top");
  Settings theirs = base;
  theirs.appearance = Appearance::kLight;
  theirs.show_faults = false;
  theirs.controls.inputs["view.front"] = {"G"};
  mine.plugins.enabled = {{"a.b", false}};
  theirs.plugins.enabled = {{"a.c", false}};
  const Settings merged = Merge(base, mine, theirs);
  EXPECT_EQ(merged.appearance, Appearance::kDark);
  EXPECT_FALSE(merged.show_faults);
  EXPECT_EQ(merged.controls.inputs, (CustomInputs{{"view.front", {"G"}}}));
  EXPECT_EQ(merged.plugins.enabled.size(), 2U);
}

TEST_F(ProfileTest, PluginEntriesThatAreNotUnderstoodAreReportedAndKept) {
  WriteProfile(R"(<plugins><plugin id="a.b" enabled="maybe"/><plugin id="a.c" enabled="false"/>
<open extension="" plugin="a.c"/></plugins>)");
  const Profile profile = MustOpen();
  EXPECT_EQ(profile.settings.plugins.enabled.size(), 1U);
  EXPECT_TRUE(profile.settings.plugins.to_open.empty());
  EXPECT_EQ(profile.notes.size(), 2U);
  Settings changed = profile.settings;
  changed.plugins.enabled.erase("a.c");
  MustSave(profile.settings, changed);
  EXPECT_NE(Read(path()).find("maybe"), std::string::npos);
  EXPECT_EQ(Read(path()).find("a.c\" enabled"), std::string::npos);
}

#ifdef __linux__
TEST_F(ProfileTest, EndingTheProcessWhileWritingLosesNothing) {
  MustSave(MustOpen().settings, AllChanged());
  for (int i = 0; i < 30; ++i) {
    const pid_t child = fork();
    ASSERT_GE(child, 0);
    if (child == 0) {
      Settings a = AllChanged();
      Settings b = a;
      b.controls.orbit_speed = 7;
      while (true) {
        static_cast<void>(SaveProfile(path(), a, b));
        std::swap(a, b);
      }
    }
    usleep(static_cast<useconds_t>(2000 + i * 700));
    kill(child, SIGKILL);
    waitpid(child, nullptr, 0);
    Profile profile = MustOpen();
    EXPECT_FALSE(profile.was_damaged);
    profile.settings.controls.orbit_speed = AllChanged().controls.orbit_speed;
    EXPECT_EQ(profile.settings, AllChanged());
  }
}
#endif

}  // namespace
}  // namespace mulciber
