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
  return {.appearance = Appearance::kDark,
          .units = LengthUnit::kInches,
          .show_faults = false,
          .view_style = ViewStyle::kWireframe,
          .projection = Projection::kOrthographic,
          .undo_memory_mib = 256,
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
                                  {"view.isometric", {}}}}};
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
