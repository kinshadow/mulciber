#ifndef MULCIBER_CORE_IO_REPLACEMENT_FILE_H_
#define MULCIBER_CORE_IO_REPLACEMENT_FILE_H_

#include <filesystem>

namespace mulciber {

// A place beside a file to write its new contents, so that the old ones stay whole until the new
// ones are ready. Unless Commit() succeeds, the new contents are removed at the end. Close every
// stream that writes to path() before calling Commit() or destroying this.
class ReplacementFile {
 public:
  // If `destination` is a symbolic link, the file that it points to is replaced, not the link.
  explicit ReplacementFile(const std::filesystem::path& destination);
  ReplacementFile(const ReplacementFile&) = delete;
  ReplacementFile& operator=(const ReplacementFile&) = delete;
  ~ReplacementFile();

  // Doesn't exist yet.
  const std::filesystem::path& path() const { return temporary_; }

  // Waits until the new contents are on the disk, then puts them in place in one step. Keeps the
  // permissions of the old file. If it returns false, the old file is unchanged.
  [[nodiscard]] bool Commit();

 private:
  std::filesystem::path destination_;
  std::filesystem::path temporary_;
  bool committed_ = false;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_REPLACEMENT_FILE_H_
