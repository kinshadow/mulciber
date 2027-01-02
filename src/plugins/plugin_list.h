#ifndef MULCIBER_PLUGINS_PLUGIN_LIST_H_
#define MULCIBER_PLUGINS_PLUGIN_LIST_H_

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/profile/settings.h"

namespace mulciber {

// What plugin.json says about a plugin. See docs/plugins.md.
struct PluginInfo {
  struct Format {
    std::string name;                     // Such as "STL".
    std::vector<std::string> extensions;  // In lower case and without the dot.
    // Extensions of files that an export may write beside the first.
    std::vector<std::string> companions;
  };

  // Something that the user can set before a tool runs.
  struct Setting {
    enum class Kind { kNumber, kSwitch, kChoice, kText, kColor, kFilament };

    std::string id;
    std::string name;
    Kind kind = Kind::kNumber;
    std::string about = {};  // A sentence, or nothing.
    // As in ToolValues, except that a filament has none.
    std::string initial;
    // Only for a number.
    double minimum = 0;
    double maximum = 0;
    bool is_whole = false;
    std::string unit = {};  // "mm", "deg", "%" or nothing.
    // Only for a choice: the ID and the name of each.
    std::vector<std::pair<std::string, std::string>> choices = {};
  };
  struct Tool {
    std::string id;
    std::string name;
    std::string about;  // A sentence, or nothing.
    bool needs_selection = true;
    std::vector<Setting> settings;
  };

  enum class Kind { kNative, kPython };

  std::string id;
  std::string name;
  std::string version;
  std::string author;
  std::string license;
  std::vector<Format> formats;
  std::vector<Tool> tools;
  bool imports = false;
  bool exports = false;
  Kind kind = Kind::kNative;
  std::filesystem::path folder;
  // What the worker loads: a library, or the __init__.py of a Python package.
  std::filesystem::path entry;
  bool is_included = false;  // Comes with the app, so it can't be removed.
  bool is_enabled = true;
  // False if it needs another version of the interface.
  bool fits = true;

  bool Reads(std::string_view extension) const;
  // The format to write for this extension, or null.
  const Format* FormatToWrite(std::string_view extension) const;
};

// The settings of a tool by their IDs. A number has a point for its decimals, a switch is "0" or
// "1", a choice is its ID, a color is like "#ff8000", and a filament is its number, counted from 1.
using ToolValues = std::map<std::string, std::string, std::less<>>;

// A value that the tool can work with: this one if it can be used, or the nearest to it, or the
// first value of the setting.
[[nodiscard]] std::string CorrectedValue(const PluginInfo::Setting& setting,
                                         const std::string& value);

// What plugin.json in this folder says. Its text is made safe to show. Nothing if it can't be used
// by any version of the app.
std::optional<PluginInfo> ReadPluginInfo(const std::filesystem::path& folder, bool is_included);

// Where to look for plugins, and the program that runs them.
struct PluginPlaces {
  std::filesystem::path worker;
  std::filesystem::path included;  // Has a folder for each plugin.
  // The same, for those that the user installed. Not made if it is missing, and may be empty.
  std::filesystem::path installed = {};
  // The Python that runs those that are written in it.
  std::filesystem::path python = {};

  // Beside the app, and in the user's data. Needs a QCoreApplication.
  static PluginPlaces Standard();
};

// The plugins, found without starting any. Never changes, so that threads can share it.
class PluginList {
 public:
  // Called with the ID when a plugin crashed, or did what it was asked. By any thread.
  using Observer = std::function<void(const std::string& id, bool crashed)>;

  // A format that several plugins can open, or export.
  struct Contest {
    bool is_export = false;
    std::string extension;
    std::vector<const PluginInfo*> plugins;  // The one in use first.
  };

  PluginList() = default;
  // Leaves out what can't be read.
  explicit PluginList(const PluginPlaces& places, PluginSettings settings = {},
                      Observer observer = {});

  const std::filesystem::path& worker() const { return worker_; }
  const std::filesystem::path& python() const { return python_; }
  // Those that can be used. Included ones come first, and then they are sorted by ID.
  const std::vector<PluginInfo>& plugins() const { return plugins_; }
  // Also those that are turned off, or don't fit.
  const std::vector<PluginInfo>& all() const { return all_; }

  // Those for this extension, best first.
  std::vector<const PluginInfo*> Readers(std::string_view extension) const;
  std::vector<const PluginInfo*> Writers(std::string_view extension) const;
  std::vector<Contest> Contests() const;

  void Report(const std::string& id, bool crashed) const;

 private:
  std::filesystem::path worker_;
  std::filesystem::path python_;
  std::vector<PluginInfo> plugins_;
  std::vector<PluginInfo> all_;
  PluginSettings settings_;
  Observer observer_;
};

using PluginListPtr = std::shared_ptr<const PluginList>;

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_PLUGIN_LIST_H_
