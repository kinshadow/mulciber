#include "core/io/replacement_file.h"

#include <string>
#include <system_error>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace mulciber {
namespace {

namespace fs = std::filesystem;

// Otherwise a power cut soon after replacing a file could leave neither the old nor the new one.
bool FlushToDisk(const fs::path& path) {
#ifdef _WIN32
  const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return false;
  }
  const bool flushed = FlushFileBuffers(file) != 0;
  return CloseHandle(file) != 0 && flushed;
#else
  const int file = open(path.c_str(), O_WRONLY | O_CLOEXEC);
  if (file < 0) {
    return false;
  }
  const bool flushed = fsync(file) == 0;
  return close(file) == 0 && flushed;
#endif
}

}  // namespace

ReplacementFile::ReplacementFile(const fs::path& destination) : destination_(destination) {
  std::error_code error;
  if (fs::is_symlink(destination, error)) {
    const fs::path target = fs::weakly_canonical(destination, error);
    if (!error) {
      destination_ = target;
    }
  }
  temporary_ = destination_;
  temporary_ += ".tmp";
  // Someone else's file may have this name.
  for (int i = 2; fs::exists(temporary_, error); ++i) {
    temporary_ = destination_;
    temporary_ += "." + std::to_string(i) + ".tmp";
  }
}

ReplacementFile::~ReplacementFile() {
  if (!committed_) {
    std::error_code ignored;
    fs::remove(temporary_, ignored);
  }
}

bool ReplacementFile::Commit() {
  std::error_code error;
  const fs::file_status old = fs::status(destination_, error);
  if (fs::is_regular_file(old)) {
    fs::permissions(temporary_, old.permissions() | fs::perms::owner_write, error);
  }
  if (!FlushToDisk(temporary_)) {
    return false;
  }
  fs::rename(temporary_, destination_, error);
  committed_ = !error;
  return committed_;
}

}  // namespace mulciber
