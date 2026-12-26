#include "assimp/assimp_files.h"

#include <algorithm>
#include <assimp/IOStream.hpp>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <utility>

namespace mulciber_plugins {
namespace {

// What all files here have in common: they are only read.
class ReadOnlyFile : public Assimp::IOStream {
 public:
  std::size_t Read(void* buffer, std::size_t size, std::size_t count) override {
    if (size == 0) {
      return 0;
    }
    const std::size_t items = std::min(count, (FileSize() - position_) / size);
    const std::size_t done = ReadAt(position_, std::span(static_cast<char*>(buffer), items * size));
    position_ += done;
    return done / size;
  }
  std::size_t Write(const void* /*buffer*/, std::size_t /*size*/, std::size_t /*count*/) override {
    return 0;
  }
  aiReturn Seek(std::size_t offset, aiOrigin origin) override {
    const std::size_t size = FileSize();
    std::size_t start = 0;
    if (origin == aiOrigin_CUR) {
      start = position_;
    } else if (origin == aiOrigin_END) {
      // Assimp means this many bytes before the end.
      if (offset > size) {
        return aiReturn_FAILURE;
      }
      position_ = size - offset;
      return aiReturn_SUCCESS;
    }
    if (offset > size - start) {
      return aiReturn_FAILURE;
    }
    position_ = start + offset;
    return aiReturn_SUCCESS;
  }
  std::size_t Tell() const override { return position_; }
  void Flush() override {}

 private:
  virtual std::size_t ReadAt(std::size_t offset, std::span<char> buffer) const = 0;

  std::size_t position_ = 0;
};

class JobFile : public ReadOnlyFile {
 public:
  explicit JobFile(const mulciber_sdk::Job& job) : job_(job) {}
  std::size_t FileSize() const override { return static_cast<std::size_t>(job_.file_size()); }

 private:
  std::size_t ReadAt(std::size_t offset, std::span<char> buffer) const override {
    return job_.Read(offset, buffer);
  }

  const mulciber_sdk::Job& job_;
};

class Neighbor : public ReadOnlyFile {
 public:
  explicit Neighbor(std::string contents) : contents_(std::move(contents)) {}
  std::size_t FileSize() const override { return contents_.size(); }

 private:
  std::size_t ReadAt(std::size_t offset, std::span<char> buffer) const override {
    std::memcpy(buffer.data(), contents_.data() + offset, buffer.size());
    return buffer.size();
  }

  std::string contents_;
};

std::string_view WithoutDot(std::string_view name) {
  return name.starts_with("./") ? name.substr(2) : name;
}

// Of a name in an address, where %20 stands for a space.
std::string Decode(std::string_view name) {
  std::string result;
  for (std::size_t i = 0; i < name.size(); ++i) {
    unsigned int byte = 0;
    const char* const digits = name.data() + i + 1;
    if (name[i] == '%' && i + 2 < name.size() &&
        std::from_chars(digits, digits + 2, byte, 16).ptr == digits + 2) {
      result += static_cast<char>(byte);
      i += 2;
    } else {
      result += name[i];
    }
  }
  return result;
}

}  // namespace

AssimpFiles::AssimpFiles(const mulciber_sdk::Job& job, std::string name)
    : job_(job), name_(std::move(name)) {}

bool AssimpFiles::Exists(const char* name) const {
  std::string contents;
  return WithoutDot(name) == name_ || ReadNeighbor(name, contents);
}

bool AssimpFiles::ReadNeighbor(std::string_view name, std::string& contents) const {
  // Files of glTF and COLLADA name others by address, and some programs forget that.
  return job_.ReadNeighbor(Decode(WithoutDot(name)), contents) ||
         job_.ReadNeighbor(WithoutDot(name), contents);
}

Assimp::IOStream* AssimpFiles::Open(const char* name, const char* mode) {
  if (std::string_view(mode).find_first_of("wa+") != std::string_view::npos) {
    return nullptr;
  }
  if (WithoutDot(name) == name_) {
    return new JobFile(job_);  // Assimp gives it back to Close().
  }
  std::string contents;
  return ReadNeighbor(name, contents) ? new Neighbor(std::move(contents)) : nullptr;
}

void AssimpFiles::Close(Assimp::IOStream* file) { delete file; }

}  // namespace mulciber_plugins
