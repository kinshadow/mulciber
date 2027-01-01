#ifndef MULCIBER_TESTS_PLUGINS_IMPORT_FIXTURE_H_
#define MULCIBER_TESTS_PLUGINS_IMPORT_FIXTURE_H_

#include <gtest/gtest.h>

#include <QTemporaryDir>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <variant>

#include "platform/shared_library.h"
#include "plugins/import_file.h"

namespace mulciber {

using Kind = LoadError::Kind;
using Result = std::variant<ImportedFile, LoadError>;

inline std::filesystem::path Utf8Path(std::string_view text) {
  return {std::u8string(text.begin(), text.end())};
}

// Runs the real plugins in the real worker, on files that a test writes.
class ImportTest : public testing::Test {
 protected:
  ImportTest() : folder_(files_.path().toStdU16String()) {
    // Plugins are installed in one folder.
    const std::filesystem::path plugins = folder_ / "plugins";
    std::filesystem::create_directories(plugins);
    for (const char* name : {"assimp", "gltf", "obj", "ply", "stl", "svg"}) {
      std::filesystem::copy(Utf8Path(PLUGIN_DIR) / name, plugins / name);
    }
    std::filesystem::copy(Utf8Path(BAD_PLUGIN_DIR), plugins / "bad");
    places_ = {Utf8Path(WORKER_PATH), plugins, {}, PythonIn(Utf8Path(PYTHON_DIR))};
    plugins_ = PluginList(places_);
  }

  // In a folder of its own, with a name that isn't English.
  std::filesystem::path Write(std::string_view name, std::string_view contents) const {
    const std::filesystem::path path = folder_ / Utf8Path("模型 é") / Utf8Path(name);
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << contents;
    return path;
  }

  Result Import(const std::filesystem::path& path, const ImportOptions& options = {}) {
    return ImportFile(plugins_, path, progress_, options);
  }

  // Runs the plugin that behaves badly.
  Result Misbehave(std::string_view action, const ImportOptions& options = {}) {
    return Import(Write("file.bad", "bad " + std::string(action)), options);
  }

  static Kind ErrorOf(const Result& result) {
    if (std::holds_alternative<ImportedFile>(result)) {
      ADD_FAILURE() << "it was imported";
      return Kind::kNothingToShow;
    }
    return std::get<LoadError>(result).kind;
  }

  static ImportedFile FileOf(const Result& result) {
    if (const auto* error = std::get_if<LoadError>(&result)) {
      ADD_FAILURE() << "error " << static_cast<int>(error->kind) << ' ' << error->detail;
      return {};
    }
    return std::get<ImportedFile>(result);
  }

  QTemporaryDir files_;
  std::filesystem::path folder_;
  PluginPlaces places_;
  PluginList plugins_;
  LoadProgress progress_;
};

}  // namespace mulciber

#endif  // MULCIBER_TESTS_PLUGINS_IMPORT_FIXTURE_H_
