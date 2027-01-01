// Stands for a slicer: writes the arguments that it gets to the file that the first one names, one
// on each line. The file appears once it is complete.

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

int Write(const std::vector<std::filesystem::path>& arguments) {
  if (arguments.empty()) {
    return 1;
  }
  std::filesystem::path unfinished = arguments.front();
  unfinished += ".part";
  {
    std::ofstream file(unfinished, std::ios::binary);
    for (std::size_t i = 1; i < arguments.size(); ++i) {
      const std::u8string text = arguments[i].u8string();
      file << std::string(text.begin(), text.end()) << '\n';
    }
    if (!file) {
      return 1;
    }
  }
  std::error_code error;
  std::filesystem::rename(unfinished, arguments.front(), error);
  return error ? 1 : 0;
}

}  // namespace

#ifdef _WIN32
int wmain(int count, wchar_t** values) { return Write({values + 1, values + count}); }
#else
int main(int count, char** values) { return Write({values + 1, values + count}); }
#endif
