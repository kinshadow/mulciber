#include "plugins/plugin_package.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/io/package.h"
#include "import_fixture.h"
#include "mulciber_plugin.h"
#include "platform/shared_library.h"

namespace mulciber {
namespace {

namespace fs = std::filesystem;
using Error = PluginPackageError;

std::string Manifest(std::string_view id, std::string_view version = "1.0",
                     std::string_view interface_version = {}) {
  std::string text = R"json({"id": "ID", "name": "Bad copy", "version": "VERSION",
"author": "A\u202e\nB", "license": "MIT", "interface": "INTERFACE", "kind": "native",
"provides": ["importer", "exporter"], "entry": "bad",
"formats": [{"name": "Bad (*.exe)", "extensions": ["BAD", "stl"]}]})json";
  const std::string current =
      std::to_string(MULCIBER_INTERFACE_MAJOR) + "." + std::to_string(MULCIBER_INTERFACE_MINOR);
  const auto fill_in = [&text](std::string_view place, std::string_view value) {
    text.replace(text.find(place), place.size(), value);
  };
  fill_in("ID", id);
  fill_in("VERSION", version);
  fill_in("INTERFACE", interface_version.empty() ? current : interface_version);
  return text;
}

class PluginPackageTest : public ImportTest {
 protected:
  PluginPackageTest() {
    places_.installed = folder_ / Utf8Path("data é") / "plugins";
    fs::remove_all(folder_ / "plugins" / "bad");
    const std::string library = SharedLibraryName("bad");
    std::ifstream file(Utf8Path(BAD_PLUGIN_DIR) / library, std::ios::binary);
    library_part_ = "bin/" + std::string(PluginSystem()) + "/" + library;
    library_ = std::string(std::istreambuf_iterator<char>(file), {});
  }

  Package::NewParts GoodParts(const std::string& manifest = Manifest("a.b")) const {
    return {{"plugin.json", manifest},
            {"LICENSE", "MIT"},
            {library_part_, library_},
            {"bin/other-system/bad.so", "not for us"}};
  }

  std::variant<UnpackedPlugin, Error> Unpack(const Package::NewParts& parts) {
    const fs::path path = folder_ / "test.mulciberplugin";
    EXPECT_FALSE(Package::Create(path, parts).has_value());
    return UnpackedPlugin::Unpack(path, places_);
  }

  std::optional<Error> ErrorOfUnpacking(const Package::NewParts& parts) {
    const auto result = Unpack(parts);
    const auto* const error = std::get_if<Error>(&result);
    return error != nullptr ? std::optional(*error) : std::nullopt;
  }

  void Install(const Package::NewParts& parts) {
    auto unpacked = Unpack(parts);
    ASSERT_TRUE(std::holds_alternative<UnpackedPlugin>(unpacked));
    EXPECT_TRUE(std::get<UnpackedPlugin>(unpacked).Install());
  }

  // How many folders and files there are where plugins get installed.
  std::ptrdiff_t InstalledCount() const {
    std::error_code error;
    const fs::directory_iterator entries(places_.installed, error);
    return error ? 0 : std::distance(begin(entries), end(entries));
  }

  std::string library_part_;
  std::string library_;
};

TEST_F(PluginPackageTest, AnInstalledPluginWorksAndCanBeRemoved) {
  EXPECT_EQ(PluginList(places_).all().size(), 6U);
  Install(GoodParts());
  EXPECT_EQ(InstalledCount(), 1);
  plugins_ = PluginList(places_);
  ASSERT_EQ(plugins_.plugins().size(), 7U);
  const PluginInfo plugin = plugins_.plugins().back();
  EXPECT_EQ(plugin.id, "a.b");
  EXPECT_FALSE(plugin.is_included);
  EXPECT_FALSE(fs::exists(plugin.folder / "bin" / "other-system"));
  EXPECT_EQ(FileOf(Misbehave("nothing")).scene.objects.size(), 1U);

  EXPECT_TRUE(RemovePlugin(plugin));
  EXPECT_EQ(InstalledCount(), 0);
  EXPECT_FALSE(RemovePlugin(plugins_.plugins().front()));
  EXPECT_EQ(PluginList(places_).all().size(), 6U);
}

TEST_F(PluginPackageTest, RemovingWaitsForAProgramThatIsJustEnding) {
  Install(GoodParts());
  const PluginInfo plugin = PluginList(places_).plugins().back();
  // An open file keeps its folder in place on Windows, like a program that runs from there.
  std::ifstream in_use(plugin.entry, std::ios::binary);
  ASSERT_TRUE(in_use.is_open());
  std::thread ending([&in_use] {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    in_use.close();
  });
  EXPECT_TRUE(RemovePlugin(plugin));
  ending.join();
  EXPECT_EQ(InstalledCount(), 0);
}

TEST_F(PluginPackageTest, NothingIsInstalledOrLeftWithoutBeingAsked) {
  {
    const auto unpacked = Unpack(GoodParts());
    ASSERT_TRUE(std::holds_alternative<UnpackedPlugin>(unpacked));
    const PluginInfo& info = std::get<UnpackedPlugin>(unpacked).info();
    // Nothing in it can change how it looks.
    EXPECT_EQ(info.author, "A B");
    EXPECT_EQ(info.formats.at(0).name, "Bad *.exe");
    EXPECT_EQ(PluginList(places_).all().size(), 6U);
  }
  EXPECT_EQ(InstalledCount(), 0);
}

TEST_F(PluginPackageTest, ANewVersionReplacesTheOldOne) {
  Install(GoodParts(Manifest("a.b", "1.0")));
  Install(GoodParts(Manifest("a.b", "2.0")));
  EXPECT_EQ(InstalledCount(), 1);
  EXPECT_EQ(PluginList(places_).plugins().back().version, "2.0");
}

TEST_F(PluginPackageTest, RefusesWhatCanNotWork) {
  EXPECT_EQ(ErrorOfUnpacking({{"model.stl", "solid"}}), Error::kNotAPlugin);
  EXPECT_EQ(ErrorOfUnpacking(GoodParts("{")), Error::kNotAPlugin);
  EXPECT_EQ(ErrorOfUnpacking(GoodParts(Manifest("a.b", "1.0", "7.0"))), Error::kOtherInterface);
  EXPECT_EQ(ErrorOfUnpacking({{"plugin.json", Manifest("a.b")}, {"bin/other/bad.so", "x"}}),
            Error::kOtherSystem);
  EXPECT_EQ(ErrorOfUnpacking(GoodParts(Manifest("io.github.kinshadow.stl"))), Error::kIncluded);
  const fs::path text = Write("text.mulciberplugin", "Hello");
  EXPECT_EQ(std::get<Error>(UnpackedPlugin::Unpack(text, places_)), Error::kNotAPlugin);
  EXPECT_EQ(std::get<Error>(UnpackedPlugin::Unpack(folder_ / "missing", places_)),
            Error::kCannotRead);
  EXPECT_EQ(InstalledCount(), 0);
}

TEST_F(PluginPackageTest, RefusesNamesThatCouldLeadElsewhere) {
  for (const char* id : {"", "../a", "a/b", "A.b", ".a", "a.", "a b"}) {
    EXPECT_EQ(ErrorOfUnpacking(GoodParts(Manifest(id))), Error::kNotAPlugin) << id;
  }
  for (const char* name : {"nul", "data/COM1.txt", "a.dll.", "a ", "what?", "a\nb"}) {
    Package::NewParts parts = GoodParts();
    parts.emplace_back(name, "x");
    EXPECT_EQ(ErrorOfUnpacking(parts), Error::kNotAPlugin) << name;
  }
  std::string manifest = Manifest("a.b");
  manifest.replace(manifest.find("BAD"), 3, "../x");
  EXPECT_EQ(ErrorOfUnpacking(GoodParts(manifest)), Error::kNotAPlugin);
  EXPECT_EQ(InstalledCount(), 0);
}

TEST_F(PluginPackageTest, WhatAnInterruptedInstallationLeftIsRemovedLater) {
  const fs::path old = places_.installed / ".new-abc";
  const fs::path recent = places_.installed / ".new-def";
  fs::create_directories(old / "plugin");
  fs::create_directories(recent / "plugin");
  fs::last_write_time(old, fs::file_time_type::clock::now() - std::chrono::hours(48));
  EXPECT_EQ(PluginList(places_).all().size(), 6U);
  Install(GoodParts());
  EXPECT_FALSE(fs::exists(old));
  EXPECT_TRUE(fs::exists(recent));
}

TEST_F(PluginPackageTest, AnInstalledPluginCanNotReplaceAnIncludedOne) {
  Install(GoodParts());
  std::ofstream(places_.installed / "plugin.a.b" / "plugin.json")
      << Manifest("io.github.kinshadow.stl");
  const PluginList list(places_);
  EXPECT_EQ(list.all().size(), 6U);
  EXPECT_TRUE(list.Readers("stl").at(0)->is_included);
}

TEST_F(PluginPackageTest, PluginsForAnotherVersionAreListedButNotUsed) {
  Install(GoodParts());
  std::ofstream(places_.installed / "plugin.a.b" / "plugin.json") << Manifest("a.b", "1.0", "7.0");
  const PluginList list(places_);
  EXPECT_EQ(list.plugins().size(), 6U);
  ASSERT_EQ(list.all().size(), 7U);
  EXPECT_FALSE(list.all().back().fits);
}

TEST_F(PluginPackageTest, TheUserChoosesWhichPluginsAreUsed) {
  Install(GoodParts());
  const std::string stl = "io.github.kinshadow.stl";
  // Included ones are used unless the user says otherwise.
  const PluginList list(places_);
  EXPECT_EQ(list.Readers("stl").at(0)->id, stl);
  const auto contests = list.Contests();
  ASSERT_EQ(contests.size(), 2U);
  EXPECT_EQ(contests[0].extension, "stl");
  EXPECT_FALSE(contests[0].is_export);
  EXPECT_TRUE(contests[1].is_export);
  EXPECT_EQ(contests[1].plugins.size(), 2U);

  const PluginList chosen(places_, {.to_open = {{"stl", "a.b"}}});
  EXPECT_EQ(chosen.Readers("stl").at(0)->id, "a.b");
  EXPECT_EQ(chosen.Readers("stl").at(1)->id, stl);
  EXPECT_EQ(chosen.Writers("stl").at(0)->id, stl);

  const PluginList off(places_, {.enabled = {{stl, false}}, .to_open = {{"stl", stl}}});
  EXPECT_EQ(off.all().size(), 7U);
  ASSERT_EQ(off.Readers("stl").size(), 1U);
  EXPECT_EQ(off.Readers("stl").at(0)->id, "a.b");
  EXPECT_TRUE(off.Contests().empty());
}

TEST_F(PluginPackageTest, TellsWhichPluginsCrashAndWhichWork) {
  Install(GoodParts());
  std::vector<std::pair<std::string, bool>> runs;
  plugins_ = PluginList(places_, {}, [&runs](const std::string& id, bool crashed) {
    runs.emplace_back(id, crashed);
  });
  EXPECT_EQ(ErrorOf(Misbehave("crash")), Kind::kPluginCrashed);
  EXPECT_EQ(FileOf(Misbehave("nothing")).scene.objects.size(), 1U);
  // It refuses the file, which is no crash.
  EXPECT_EQ(ErrorOf(Misbehave("something else")), Kind::kImportFailed);
  EXPECT_EQ(runs, (std::vector<std::pair<std::string, bool>>{{"a.b", true}, {"a.b", false}}));
}

}  // namespace
}  // namespace mulciber
