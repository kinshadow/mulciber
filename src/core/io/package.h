#ifndef MULCIBER_CORE_IO_PACKAGE_H_
#define MULCIBER_CORE_IO_PACKAGE_H_

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace mulciber {

enum class PackageError {
  kCannotOpen,
  kNotAZip,
  kUnsafeName,  // A part's name points outside the package, or appears twice.
  kTooLarge,
  kDamaged,
  kCannotWrite,
  kRefused,  // By `may_replace` of WriteCopy().
};

// True for a relative path with forward slashes that stays inside the package.
[[nodiscard]] bool IsSafePartName(std::string_view name);

// A 3MF file seen as a zip of named parts. Not thread-safe, not even for reading. Keeps the file
// open.
class Package {
 public:
  struct Limits {
    std::size_t parts = 100'000;
    std::uint64_t unpacked_bytes = std::uint64_t{16} << 30;
  };

  // Names and contents, in the order of the file.
  using NewParts = std::vector<std::pair<std::string, std::string>>;

  // New contents for parts, by name. Nothing removes the part.
  using Changes = std::map<std::string, std::optional<std::string>, std::less<>>;

  // Checks the names and sizes of all parts, but doesn't unpack them.
  [[nodiscard]] static std::variant<Package, PackageError> Open(const std::filesystem::path& path,
                                                                const Limits& limits);
  [[nodiscard]] static std::variant<Package, PackageError> Open(const std::filesystem::path& path) {
    return Open(path, Limits{});
  }

  // Writes a new package, in the same careful way as WriteCopy().
  [[nodiscard]] static std::optional<PackageError> Create(const std::filesystem::path& destination,
                                                          const NewParts& parts);

  Package(Package&& other) noexcept;
  Package& operator=(Package&& other) noexcept;
  Package(const Package&) = delete;
  Package& operator=(const Package&) = delete;
  ~Package();

  // In the order of the file. Without folders.
  const std::vector<std::string>& part_names() const;

  // Nothing if there is no such part, or if it is damaged.
  [[nodiscard]] std::optional<std::string> Read(std::string_view name);

  // Unpacks a part piece by piece, for parts that are too large to hold. Stops early if `consume`
  // returns false, which counts as success. Returns false if there is no such part, or if it is
  // damaged, which may only show after all pieces.
  [[nodiscard]] bool ReadInPieces(std::string_view name,
                                  const std::function<bool(std::string_view)>& consume);

  // The unpacked size that the file claims, or 0 if there is no such part.
  std::uint64_t UnpackedSize(std::string_view name);

  // Writes a new package to `destination`: the parts in `changes`, and all others copied without
  // unpacking them. Replaces an existing file only after the new one is written and checked.
  // Returns nothing on success. `destination` may be the file that this package has open, so it is
  // closed, and this must not be used again. `may_replace` is asked just before the new file is put
  // in place, and stops that by returning false.
  [[nodiscard]] std::optional<PackageError> WriteCopy(
      const std::filesystem::path& destination, const Changes& changes,
      const std::function<bool()>& may_replace = {});

 private:
  struct Impl;

  explicit Package(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_PACKAGE_H_
