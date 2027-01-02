#include "plugins/plugin_package.h"

#include <QString>
#include <QTemporaryDir>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "core/io/package.h"
#include "platform/shared_library.h"

namespace mulciber {
namespace {

namespace fs = std::filesystem;

using Error = PluginPackageError;

fs::path ToPath(std::string_view utf8) { return {std::u8string(utf8.begin(), utf8.end())}; }

// Whether every system can have a file with this name, and it is that file. Windows gives some
// names another meaning, such as "nul" or "a.dll.".
bool IsPortableName(std::string_view name) {
  constexpr std::array<std::string_view, 6> kDevices = {"con", "prn", "aux", "nul", "com", "lpt"};
  while (!name.empty()) {
    const std::size_t slash = std::min(name.find('/'), name.size());
    const std::string_view piece = name.substr(0, slash);
    std::string stem(piece.substr(0, piece.find('.')));
    std::ranges::transform(stem, stem.begin(), [](char c) {
      return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    });
    const bool has_number =
        stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt"));
    if (piece.ends_with('.') || piece.ends_with(' ') ||
        piece.find_first_of("<>:\"|?*") != std::string_view::npos ||
        std::ranges::any_of(piece, [](char c) { return static_cast<unsigned char>(c) < ' '; }) ||
        std::ranges::find(kDevices, std::string_view(has_number ? stem.substr(0, 3) : stem)) !=
            kDevices.end()) {
      return false;
    }
    name.remove_prefix(std::min(slash + 1, name.size()));
  }
  return true;
}

// Libraries for other systems aren't needed.
bool IsNeeded(std::string_view name) {
  return !name.starts_with("bin/") || name.starts_with("bin/" + std::string(PluginSystem()) + "/");
}

std::optional<Error> WriteParts(Package& package, const fs::path& folder) {
  for (const std::string& name : package.part_names()) {
    if (!IsNeeded(name)) {
      continue;
    }
    if (!IsPortableName(name)) {
      return Error::kNotAPlugin;
    }
    const fs::path path = folder / ToPath(name);
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    // Two names may be the same file on this system.
    if (error || fs::exists(path, error)) {
      return error ? Error::kCannotWrite : Error::kNotAPlugin;
    }
    std::ofstream file(path, std::ios::binary);
    const bool is_whole = package.ReadInPieces(name, [&file](std::string_view piece) {
      return static_cast<bool>(
          file.write(piece.data(), static_cast<std::streamsize>(piece.size())));
    });
    if (!file.flush()) {
      return Error::kCannotWrite;
    }
    if (!is_whole) {
      return Error::kNotAPlugin;
    }
  }
  return std::nullopt;
}

// What was left behind when the app or the computer stopped. Not what another copy of the app may
// be doing just now.
void RemoveLeftovers(const fs::path& folder) {
  constexpr std::chrono::hours kOld{24};
  std::error_code error;
  std::vector<fs::path> old;
  for (fs::directory_iterator entry(folder, error), end; !error && entry != end;
       entry.increment(error)) {
    std::error_code time_error;
    const auto time = entry->last_write_time(time_error);
    if (entry->path().filename().u8string().starts_with(u8'.') && !time_error &&
        fs::file_time_type::clock::now() - time > kOld) {
      old.push_back(entry->path());
    }
  }
  for (const fs::path& path : old) {
    fs::remove_all(path, error);
  }
}

// On Windows, a folder can't be moved while a program uses a file in it. One that was just told to
// stop does that a little longer, so this tries again for a moment.
bool MoveOnceFree(const fs::path& from, const fs::path& to) {
  constexpr int kTries = 50;
  constexpr std::chrono::milliseconds kPause{20};
  std::error_code error;
  for (int i = 0; i < kTries; ++i) {
    if (i > 0) {
      std::this_thread::sleep_for(kPause);
    }
    fs::rename(from, to, error);
    if (!error) {
      return true;
    }
    if (std::error_code missing; !fs::exists(from, missing)) {
      return false;
    }
  }
  return false;
}

// Moves a plugin to a place where it isn't used, and then deletes it. Nothing if it can't be moved.
class RetiredPlugin {
 public:
  explicit RetiredPlugin(const fs::path& plugin) : original_(plugin) {
    const fs::path pattern = plugin.parent_path() / ".old-XXXXXX";
    // Gets a name that is free.
    QTemporaryDir place(QString::fromStdU16String(pattern.u16string()));
    place.setAutoRemove(false);
    place_ = place.path().toStdU16String();
    is_retired_ = place.isValid() && MoveOnceFree(plugin, place_ / "plugin");
  }
  RetiredPlugin(const RetiredPlugin&) = delete;
  RetiredPlugin& operator=(const RetiredPlugin&) = delete;
  ~RetiredPlugin() {
    // What is still in use goes with the next installation.
    std::error_code error;
    fs::remove_all(place_, error);
  }

  bool is_retired() const { return is_retired_; }
  void Restore() {
    std::error_code error;
    fs::rename(place_ / "plugin", original_, error);
  }

 private:
  fs::path original_;
  fs::path place_;
  bool is_retired_ = false;
};

}  // namespace

UnpackedPlugin::UnpackedPlugin(std::unique_ptr<QTemporaryDir> folder, PluginInfo info,
                               fs::path destination)
    : folder_(std::move(folder)), info_(std::move(info)), destination_(std::move(destination)) {}
UnpackedPlugin::UnpackedPlugin(UnpackedPlugin&& other) noexcept = default;
UnpackedPlugin& UnpackedPlugin::operator=(UnpackedPlugin&& other) noexcept = default;
UnpackedPlugin::~UnpackedPlugin() = default;

std::variant<UnpackedPlugin, Error> UnpackedPlugin::Unpack(const fs::path& package,
                                                           const PluginPlaces& places) {
  constexpr Package::Limits kLimits{.parts = 10'000, .unpacked_bytes = std::uint64_t{1} << 30};
  try {
    auto opened = Package::Open(package, kLimits);
    if (const auto* const error = std::get_if<PackageError>(&opened)) {
      switch (*error) {
        case PackageError::kCannotOpen:
          return Error::kCannotRead;
        case PackageError::kTooLarge:
          return Error::kTooLarge;
        default:
          return Error::kNotAPlugin;
      }
    }
    std::error_code error;
    fs::create_directories(places.installed, error);
    RemoveLeftovers(places.installed);
    const fs::path pattern = places.installed / ".new-XXXXXX";
    auto folder = std::make_unique<QTemporaryDir>(QString::fromStdU16String(pattern.u16string()));
    if (places.installed.empty() || !folder->isValid()) {
      return Error::kCannotWrite;
    }
    const fs::path unpacked = fs::path(folder->path().toStdU16String()) / "plugin";
    if (const auto failure = WriteParts(std::get<Package>(opened), unpacked)) {
      return *failure;
    }
    std::optional<PluginInfo> info = ReadPluginInfo(unpacked, false);
    if (!info) {
      return Error::kNotAPlugin;
    }
    if (!info->fits) {
      return Error::kOtherInterface;
    }
    if (!fs::is_regular_file(info->entry, error)) {
      // Files of Python are the same on every system.
      return info->kind == PluginInfo::Kind::kPython ? Error::kNotAPlugin : Error::kOtherSystem;
    }
    // Asks the disk and not a list that may be old.
    const PluginList list(places);
    const auto same = std::ranges::find(list.all(), info->id, &PluginInfo::id);
    if (same != list.all().end() && same->is_included) {
      return Error::kIncluded;
    }
    // An ID alone could be a name with a meaning on Windows, such as "con.example".
    fs::path destination = places.installed / ("plugin." + info->id);
    return UnpackedPlugin(std::move(folder), *std::move(info), std::move(destination));
  } catch (const std::exception&) {
    return Error::kCannotWrite;
  }
}

bool UnpackedPlugin::Install() {
  const fs::path unpacked = info_.folder;
  std::error_code error;
  if (!fs::exists(destination_, error)) {
    fs::rename(unpacked, destination_, error);
    return !error;
  }
  RetiredPlugin earlier(destination_);
  if (!earlier.is_retired()) {
    return false;
  }
  fs::rename(unpacked, destination_, error);
  if (error) {
    earlier.Restore();
  }
  return !error;
}

bool RemovePlugin(const PluginInfo& plugin) {
  return !plugin.is_included && RetiredPlugin(plugin.folder).is_retired();
}

}  // namespace mulciber
