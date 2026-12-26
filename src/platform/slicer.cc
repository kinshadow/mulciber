#include "platform/slicer.h"

#include <algorithm>
#include <string>
#include <system_error>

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

std::vector<fs::path> UsualPlaces() {
#if defined(_WIN32)
  std::vector<fs::path> places;
  for (const wchar_t* const name : {L"ProgramW6432", L"ProgramFiles"}) {
    if (const std::wstring folder = Variable(name); !folder.empty()) {
      places.push_back(fs::path(folder) / L"Bambu Studio" / L"bambu-studio.exe");
    }
  }
  return places;
#elif defined(__APPLE__)
  return {"/Applications/BambuStudio.app",
          fs::path(Variable("HOME")) / "Applications/BambuStudio.app"};
#else
  std::vector<fs::path> places;
  const std::string folders = Variable("PATH");
  for (std::size_t start = 0; start < folders.size();) {
    const std::size_t end = std::min(folders.find(':', start), folders.size());
    // A relative one would depend on the current folder, which may be that of a model.
    if (const fs::path folder = folders.substr(start, end - start); folder.is_absolute()) {
      places.push_back(folder / "bambu-studio");
      places.push_back(folder / "BambuStudio");
    }
    start = end + 1;
  }
  // From Flatpak.
  const fs::path exported = "flatpak/exports/bin/com.bambulab.BambuStudio";
  places.push_back("/var/lib" / exported);
  places.push_back(fs::path(Variable("HOME")) / ".local/share" / exported);
  return places;
#endif
}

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

std::optional<fs::path> FindBambuStudio() {
  const std::vector<fs::path> places = UsualPlaces();
  const auto found = std::ranges::find_if(places, [](const fs::path& place) {
    std::error_code error;
    return fs::exists(place, error);
  });
  return found != places.end() ? std::optional(*found) : std::nullopt;
}

Command CommandToOpen(const fs::path& program, const fs::path& file) {
#ifdef __APPLE__
  if (program.extension() == ".app") {
    return {"/usr/bin/open", {"-a", program, file}};
  }
#endif
  return {program, {file}};
}

}  // namespace mulciber
