#ifndef MULCIBER_PLATFORM_SHARED_LIBRARY_H_
#define MULCIBER_PLATFORM_SHARED_LIBRARY_H_

#include <filesystem>
#include <string>
#include <string_view>

namespace mulciber {

// The file name of a shared library on this system, such as "foo.dll" for "foo".
std::string SharedLibraryName(std::string_view name);

// The folder for this system in the package of a plugin, such as "windows-x64".
std::string_view PluginSystem();

// The program in a folder that packaging/python/make_python.py made.
std::filesystem::path PythonIn(const std::filesystem::path& folder);

// Loads a library, and leaves it loaded until the program ends. Returns the address of a function
// in it, or null if either wasn't found. `path` must be absolute.
void* LoadFunction(const std::filesystem::path& path, const char* function);

}  // namespace mulciber

#endif  // MULCIBER_PLATFORM_SHARED_LIBRARY_H_
