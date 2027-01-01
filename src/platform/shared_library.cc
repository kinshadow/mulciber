#include "platform/shared_library.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace mulciber {

std::string_view PluginSystem() {
#if defined(_WIN32)
  return "windows-x64";
#elif defined(__APPLE__)
  return "macos-universal";
#else
  return "linux-x64";
#endif
}

std::filesystem::path PythonIn(const std::filesystem::path& folder) {
#ifdef _WIN32
  return folder / "python.exe";
#else
  return folder / "bin" / "python3";
#endif
}

#ifdef _WIN32

std::string SharedLibraryName(std::string_view name) { return std::string(name) + ".dll"; }

void* LoadFunction(const std::filesystem::path& path, const char* function) {
  // Other libraries that it needs are looked for beside it and in the system, but not in the
  // current folder, which may be that of a model.
  HMODULE library = LoadLibraryExW(
      path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  return library != nullptr ? reinterpret_cast<void*>(GetProcAddress(library, function)) : nullptr;
}

#else

std::string SharedLibraryName(std::string_view name) {
#ifdef __APPLE__
  return std::string(name) + ".dylib";
#else
  return std::string(name) + ".so";
#endif
}

void* LoadFunction(const std::filesystem::path& path, const char* function) {
  // It stays loaded on purpose.
  // NOLINTNEXTLINE(clang-analyzer-unix.Malloc)
  void* library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  return library != nullptr ? dlsym(library, function) : nullptr;
}

#endif

}  // namespace mulciber
