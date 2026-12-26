#include "core/io/package.h"

#include <miniz.h>

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <ios>
#include <set>
#include <system_error>
#include <utility>

#include "core/io/replacement_file.h"

namespace mulciber {
namespace {

std::size_t ReadAt(void* opaque, mz_uint64 offset, void* buffer, std::size_t size) {
  auto& file = *static_cast<std::ifstream*>(opaque);
  file.clear();
  file.seekg(static_cast<std::streamoff>(offset));
  file.read(static_cast<char*>(buffer), static_cast<std::streamsize>(size));
  return static_cast<std::size_t>(file.gcount());
}

std::size_t WriteAt(void* opaque, mz_uint64 offset, const void* buffer, std::size_t size) {
  auto& file = *static_cast<std::ofstream*>(opaque);
  file.seekp(static_cast<std::streamoff>(offset));
  file.write(static_cast<const char*>(buffer), static_cast<std::streamsize>(size));
  return file ? size : 0;
}

// Ends a writer on every path. Ending it doesn't finish the file.
class ZipWriter {
 public:
  explicit ZipWriter(std::ofstream& file) {
    mz_zip_zero_struct(&zip_);
    zip_.m_pWrite = WriteAt;
    zip_.m_pIO_opaque = &file;
    valid_ = mz_zip_writer_init_v2(&zip_, 0, 0) != 0;
  }
  ZipWriter(const ZipWriter&) = delete;
  ZipWriter& operator=(const ZipWriter&) = delete;
  ~ZipWriter() {
    if (valid_) {
      mz_zip_writer_end(&zip_);
    }
  }

  bool valid() const { return valid_; }

  bool Copy(mz_zip_archive& source, mz_uint index) {
    return mz_zip_writer_add_from_zip_reader(&zip_, &source, index) != 0;
  }

  bool Add(const std::string& name, const std::string& contents) {
    return mz_zip_writer_add_mem(&zip_, name.c_str(), contents.data(), contents.size(),
                                 MZ_DEFAULT_LEVEL) != 0;
  }

  bool Finish() { return mz_zip_writer_finalize_archive(&zip_) != 0; }

 private:
  mz_zip_archive zip_{};
  bool valid_ = false;
};

// Writes a package beside `destination`, reads it back, and then puts it in place. `add_parts` gets
// a ZipWriter and returns false if it fails. `may_replace` is asked last.
template <typename AddParts>
std::optional<PackageError> WriteChecked(const std::filesystem::path& destination,
                                         const AddParts& add_parts,
                                         const std::function<bool()>& may_replace) {
  ReplacementFile replacement(destination);
  {
    std::ofstream file(replacement.path(), std::ios::binary | std::ios::trunc);
    if (!file) {
      return PackageError::kCannotWrite;
    }
    ZipWriter writer(file);
    if (!writer.valid() || !add_parts(writer) || !writer.Finish() || !file.flush()) {
      return PackageError::kCannotWrite;
    }
  }
  {
    std::variant<Package, PackageError> written = Package::Open(replacement.path());
    if (!std::holds_alternative<Package>(written)) {
      return PackageError::kCannotWrite;
    }
    auto& package = std::get<Package>(written);
    if (!std::ranges::all_of(package.part_names(), [&package](const std::string& name) {
          return package.Read(name).has_value();
        })) {
      return PackageError::kDamaged;
    }
  }
  if (!may_replace()) {
    return PackageError::kRefused;
  }
  return replacement.Commit() ? std::nullopt : std::optional(PackageError::kCannotWrite);
}

}  // namespace

bool IsSafePartName(std::string_view name) {
  if (name.empty() || name.find_first_of(std::string_view("\\:\0", 3)) != std::string_view::npos) {
    return false;
  }
  // An empty piece is also how a leading slash shows.
  while (true) {
    const std::size_t slash = name.find('/');
    const std::string_view piece = name.substr(0, slash);
    if (piece.empty() || piece == "." || piece == "..") {
      return false;
    }
    if (slash == std::string_view::npos) {
      return true;
    }
    name.remove_prefix(slash + 1);
  }
}

struct Package::Impl {
  std::ifstream file;
  mz_zip_archive zip{};
  std::vector<std::string> names;
  std::map<std::string, mz_uint, std::less<>> indices;

  Impl() { mz_zip_zero_struct(&zip); }
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() { mz_zip_reader_end(&zip); }
};

Package::Package(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Package::Package(Package&& other) noexcept = default;
Package& Package::operator=(Package&& other) noexcept = default;
Package::~Package() = default;

std::variant<Package, PackageError> Package::Open(const std::filesystem::path& path,
                                                  const Limits& limits) {
  std::error_code error;
  const std::uintmax_t size = std::filesystem::file_size(path, error);
  if (error) {
    return PackageError::kCannotOpen;
  }
  auto impl = std::make_unique<Impl>();
  impl->file.open(path, std::ios::binary);
  if (!impl->file) {
    return PackageError::kCannotOpen;
  }
  impl->zip.m_pRead = ReadAt;
  impl->zip.m_pIO_opaque = &impl->file;
  if (mz_zip_reader_init(&impl->zip, size, 0) == 0) {
    return PackageError::kNotAZip;
  }

  const mz_uint count = mz_zip_reader_get_num_files(&impl->zip);
  if (count > limits.parts) {
    return PackageError::kTooLarge;
  }
  std::uint64_t unpacked_bytes = 0;
  for (mz_uint i = 0; i < count; ++i) {
    // Asked for separately, because the name in the other structure is cut off when it is long.
    std::string name(mz_zip_reader_get_filename(&impl->zip, i, nullptr, 0), '\0');
    mz_zip_archive_file_stat stat;
    if (name.empty() || mz_zip_reader_file_stat(&impl->zip, i, &stat) == 0) {
      return PackageError::kDamaged;
    }
    mz_zip_reader_get_filename(&impl->zip, i, name.data(), static_cast<mz_uint>(name.size()));
    name.pop_back();  // The size included the zero at the end.
    if (stat.m_is_directory != 0) {
      continue;
    }
    // Written this way so that the sum can't overflow.
    if (stat.m_uncomp_size > limits.unpacked_bytes - unpacked_bytes) {
      return PackageError::kTooLarge;
    }
    unpacked_bytes += stat.m_uncomp_size;
    if (!IsSafePartName(name) || !impl->indices.emplace(name, i).second) {
      return PackageError::kUnsafeName;
    }
    impl->names.push_back(std::move(name));
  }
  return Package(std::move(impl));
}

const std::vector<std::string>& Package::part_names() const { return impl_->names; }

std::optional<std::string> Package::Read(std::string_view name) {
  const auto found = impl_->indices.find(name);
  if (found == impl_->indices.end()) {
    return std::nullopt;
  }
  mz_zip_archive_file_stat stat;
  if (mz_zip_reader_file_stat(&impl_->zip, found->second, &stat) == 0) {
    return std::nullopt;
  }
  // Deflate can't shrink data more than about 1032 times. A larger claim is false, and would only
  // make us reserve memory.
  if (stat.m_uncomp_size / 1100 > stat.m_comp_size) {
    return std::nullopt;
  }
  std::string contents(static_cast<std::size_t>(stat.m_uncomp_size), '\0');
  // Also compares the checksum.
  if (mz_zip_reader_extract_to_mem(&impl_->zip, found->second, contents.data(), contents.size(),
                                   0) == 0) {
    return std::nullopt;
  }
  return contents;
}

bool Package::ReadInPieces(std::string_view name,
                           const std::function<bool(std::string_view)>& consume) {
  const auto found = impl_->indices.find(name);
  if (found == impl_->indices.end()) {
    return false;
  }
  struct IteratorEnd {
    void operator()(mz_zip_reader_extract_iter_state* state) const {
      mz_zip_reader_extract_iter_free(state);
    }
  };
  std::unique_ptr<mz_zip_reader_extract_iter_state, IteratorEnd> state(
      mz_zip_reader_extract_iter_new(&impl_->zip, found->second, 0));
  if (!state) {
    return false;
  }
  std::vector<char> piece(std::size_t{256} * 1024);
  while (const std::size_t size =
             mz_zip_reader_extract_iter_read(state.get(), piece.data(), piece.size())) {
    if (!consume({piece.data(), size})) {
      return true;
    }
  }
  // This is also what compares the size and the checksum.
  return mz_zip_reader_extract_iter_free(state.release()) != 0;
}

std::uint64_t Package::UnpackedSize(std::string_view name) {
  const auto found = impl_->indices.find(name);
  mz_zip_archive_file_stat stat;
  return found != impl_->indices.end() &&
                 mz_zip_reader_file_stat(&impl_->zip, found->second, &stat) != 0
             ? stat.m_uncomp_size
             : 0;
}

std::optional<PackageError> Package::Create(const std::filesystem::path& destination,
                                            const NewParts& parts) {
  if (!std::ranges::all_of(parts, [](const auto& part) { return IsSafePartName(part.first); })) {
    return PackageError::kUnsafeName;
  }
  const auto add_parts = [&parts](ZipWriter& writer) {
    return std::ranges::all_of(
        parts, [&writer](const auto& part) { return writer.Add(part.first, part.second); });
  };
  return WriteChecked(destination, add_parts, [] { return true; });
}

std::optional<PackageError> Package::WriteCopy(const std::filesystem::path& destination,
                                               const Changes& changes,
                                               const std::function<bool()>& may_replace) {
  if (!std::ranges::all_of(changes,
                           [](const auto& change) { return IsSafePartName(change.first); })) {
    return PackageError::kUnsafeName;
  }
  const auto add_parts = [&](ZipWriter& writer) {
    // Changed parts keep their place, since some readers want certain parts first.
    for (const std::string& name : impl_->names) {
      const auto change = changes.find(name);
      if (change != changes.end()) {
        if (change->second && !writer.Add(name, *change->second)) {
          return false;
        }
        continue;
      }
      if (!writer.Copy(impl_->zip, impl_->indices.find(name)->second)) {
        // miniz doesn't copy from archives in the format for large files, which .NET programs also
        // use for small ones.
        const std::optional<std::string> contents = Read(name);
        if (!contents || !writer.Add(name, *contents)) {
          return false;
        }
      }
    }
    return std::ranges::all_of(changes, [&](const auto& change) {
      return !change.second || impl_->indices.contains(change.first) ||
             writer.Add(change.first, *change.second);
    });
  };
  return WriteChecked(destination, add_parts, [&] {
    // Windows doesn't replace a file that is open.
    impl_.reset();
    return !may_replace || may_replace();
  });
}

}  // namespace mulciber
