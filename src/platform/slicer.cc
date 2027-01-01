#include "platform/slicer.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <cstdlib>
#endif

namespace mulciber {
namespace {

namespace fs = std::filesystem;

// The value of an environment variable, or an empty one.
fs::path::string_type Variable(const fs::path::value_type* name) {
#ifdef _WIN32
  std::wstring value(GetEnvironmentVariableW(name, nullptr, 0), L'\0');
  value.resize(GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size())));
  return value;
#else
  // Nothing in the app changes the environment while this could run.
  const char* const value = std::getenv(name);  // NOLINT(concurrency-mt-unsafe)
  return value != nullptr ? value : "";
#endif
}

bool Exists(const fs::path& path) {
  std::error_code error;
  return fs::exists(path, error);
}

// The numbers in "5.10.2" and such. Nothing if there is something else in it.
std::optional<std::vector<int>> VersionIn(std::string_view text) {
  std::vector<int> result;
  while (true) {
    int number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc() || number < 0) {
      return std::nullopt;
    }
    result.push_back(number);
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    if (text.empty()) {
      return result;
    }
    if (text.front() != '.') {
      return std::nullopt;
    }
    text.remove_prefix(1);
  }
}

#if defined(_WIN32)

std::optional<fs::path> FindIn(const fs::path& programs, KnownSlicer slicer) {
  constexpr std::array<std::string_view, 2> kCuraPrograms = {"UltiMaker-Cura.exe", "Cura.exe"};
  fs::path path;
  switch (slicer) {
    case KnownSlicer::kBambuStudio:
      path = programs / "Bambu Studio" / "bambu-studio.exe";
      break;
    case KnownSlicer::kOrcaSlicer:
      path = programs / "OrcaSlicer" / "orca-slicer.exe";
      break;
    case KnownSlicer::kPrusaSlicer:
      path = programs / "Prusa3D" / "PrusaSlicer" / "prusa-slicer.exe";
      break;
    case KnownSlicer::kCura:
      // Each version has a folder of its own.
      return FindNewestVersion(programs, "UltiMaker Cura ", kCuraPrograms);
  }
  return Exists(path) ? std::optional(path) : std::nullopt;
}

std::optional<fs::path> Find(KnownSlicer slicer) {
  for (const wchar_t* const name : {L"ProgramW6432", L"ProgramFiles"}) {
    if (const std::wstring folder = Variable(name); !folder.empty()) {
      if (auto found = FindIn(folder, slicer)) {
        return found;
      }
    }
  }
  return std::nullopt;
}

#elif defined(__APPLE__)

std::vector<std::string_view> AppsOf(KnownSlicer slicer) {
  switch (slicer) {
    case KnownSlicer::kBambuStudio:
      return {"BambuStudio.app"};
    case KnownSlicer::kOrcaSlicer:
      return {"OrcaSlicer.app"};
    case KnownSlicer::kPrusaSlicer:
      return {"PrusaSlicer.app", "Original Prusa Drivers/PrusaSlicer.app"};
    case KnownSlicer::kCura:
      break;
  }
  return {"UltiMaker Cura.app", "UltiMaker-Cura.app"};
}

std::optional<fs::path> Find(KnownSlicer slicer) {
  for (const fs::path& folder :
       {fs::path("/Applications"), fs::path(Variable("HOME")) / "Applications"}) {
    for (const std::string_view app : AppsOf(slicer)) {
      if (fs::path path = folder / app; Exists(path)) {
        return path;
      }
    }
  }
  return std::nullopt;
}

#else

struct LinuxNames {
  std::vector<std::string_view> programs;
  std::vector<std::string_view> flatpaks;
};

LinuxNames NamesOf(KnownSlicer slicer) {
  switch (slicer) {
    case KnownSlicer::kBambuStudio:
      return {{"bambu-studio", "BambuStudio"}, {"com.bambulab.BambuStudio"}};
    case KnownSlicer::kOrcaSlicer:
      return {{"orca-slicer", "OrcaSlicer"},
              {"com.orcaslicer.OrcaSlicer", "io.github.softfever.OrcaSlicer"}};
    case KnownSlicer::kPrusaSlicer:
      return {{"prusa-slicer", "PrusaSlicer"}, {"com.prusa3d.PrusaSlicer"}};
    case KnownSlicer::kCura:
      break;
  }
  return {{"cura", "UltiMaker-Cura"}, {"com.ultimaker.cura"}};
}

std::optional<fs::path> Find(KnownSlicer slicer) {
  const LinuxNames names = NamesOf(slicer);
  const std::string folders = Variable("PATH");
  for (std::size_t start = 0; start < folders.size();) {
    const std::size_t end = std::min(folders.find(':', start), folders.size());
    // A relative one would depend on the current folder, which may be that of a model.
    if (const fs::path folder = folders.substr(start, end - start); folder.is_absolute()) {
      for (const std::string_view name : names.programs) {
        if (fs::path path = folder / name; Exists(path)) {
          return path;
        }
      }
    }
    start = end + 1;
  }
  for (const fs::path& folder :
       {fs::path("/var/lib"), fs::path(Variable("HOME")) / ".local/share"}) {
    for (const std::string_view name : names.flatpaks) {
      if (fs::path path = folder / "flatpak/exports/bin" / name; Exists(path)) {
        return path;
      }
    }
  }
  return std::nullopt;
}

#endif

}  // namespace

std::string_view SystemName() {
#if defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "linux";
#endif
}

std::optional<fs::path> FindSlicer(KnownSlicer slicer) { return Find(slicer); }

std::optional<fs::path> FindNewestVersion(const fs::path& parent, std::string_view prefix,
                                          std::span<const std::string_view> names) {
  std::optional<fs::path> best;
  std::vector<int> best_version;
  std::error_code error;
  for (fs::directory_iterator entry(parent, error), end; !error && entry != end;
       entry.increment(error)) {
    const std::u8string wide = entry->path().filename().u8string();
    const std::string name(wide.begin(), wide.end());
    if (!name.starts_with(prefix)) {
      continue;
    }
    const auto version = VersionIn(std::string_view(name).substr(prefix.size()));
    if (!version || (best && *version <= best_version)) {
      continue;
    }
    const auto program = std::ranges::find_if(
        names, [&entry](std::string_view file) { return Exists(entry->path() / file); });
    if (program != names.end()) {
      best = entry->path() / *program;
      best_version = *version;
    }
  }
  return best;
}

}  // namespace mulciber
