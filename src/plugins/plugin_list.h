#ifndef MULCIBER_PLUGINS_PLUGIN_LIST_H_
#define MULCIBER_PLUGINS_PLUGIN_LIST_H_

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mulciber {

// What plugin.json says about a plugin. See docs/plugins.md.
struct PluginInfo {
  struct Format {
    std::string name;                     // Such as "STL".
    std::vector<std::string> extensions;  // In lower case and without the dot.
    // Extensions of files that an export may write beside the first.
    std::vector<std::string> companions;
  };

  std::string id;
  std::string name;
  std::string version;
  std::string author;
  std::string license;
  std::vector<Format> formats;
  bool imports = false;
  bool exports = false;
  std::filesystem::path library;

  bool Reads(std::string_view extension) const;
  // The format to write for this extension, or null.
  const Format* FormatToWrite(std::string_view extension) const;
};

// Where to look for plugins, and the program that runs them.
struct PluginPlaces {
  std::filesystem::path worker;
  std::filesystem::path folder;  // Has a folder for each plugin.

  // Beside the app. Needs a QCoreApplication.
  static PluginPlaces Standard();
};

// The installed plugins, found without starting any. Never changes, so that threads can share it.
class PluginList {
 public:
  PluginList() = default;
  // Leaves out what can't be read, or is for another version of the interface.
  explicit PluginList(const PluginPlaces& places);

  const std::filesystem::path& worker() const { return worker_; }
  const std::vector<PluginInfo>& plugins() const { return plugins_; }

 private:
  std::filesystem::path worker_;
  std::vector<PluginInfo> plugins_;  // Sorted by ID.
};

using PluginListPtr = std::shared_ptr<const PluginList>;

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_PLUGIN_LIST_H_
