#include "core/io/package.h"

#include <gtest/gtest.h>
#include <miniz.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace mulciber {
namespace {

using Parts = std::vector<std::pair<std::string, std::string>>;

class PackageTest : public testing::Test {
 protected:
  void SetUp() override {
    folder_ =
        std::filesystem::path(testing::TempDir()) /
        ("package_" + std::string(testing::UnitTest::GetInstance()->current_test_info()->name()));
    std::filesystem::remove_all(folder_);
    std::filesystem::create_directories(folder_);
  }
  void TearDown() override { std::filesystem::remove_all(folder_); }

  // Writes a zip without using the code under test.
  std::filesystem::path WriteZip(const Parts& parts, mz_uint flags = 0) {
    mz_zip_archive zip;
    mz_zip_zero_struct(&zip);
    EXPECT_TRUE(mz_zip_writer_init_heap_v2(&zip, 0, 0, flags));
    for (const auto& [name, contents] : parts) {
      EXPECT_TRUE(mz_zip_writer_add_mem(&zip, name.c_str(), contents.data(), contents.size(),
                                        MZ_BEST_COMPRESSION));
    }
    void* data = nullptr;
    std::size_t size = 0;
    EXPECT_TRUE(mz_zip_writer_finalize_heap_archive(&zip, &data, &size));
    const std::string bytes(static_cast<const char*>(data), size);
    mz_free(data);
    mz_zip_writer_end(&zip);
    return WriteBytes(bytes);
  }

  std::filesystem::path WriteBytes(std::string_view bytes) {
    std::filesystem::path path = folder_ / "input.3mf";
    std::ofstream(path, std::ios::binary) << bytes;
    return path;
  }

  static std::string ReadBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
  }

  const std::filesystem::path& folder() const { return folder_; }

 private:
  std::filesystem::path folder_;
};

Package MustOpen(const std::filesystem::path& path) {
  return std::get<Package>(Package::Open(path));
}

TEST_F(PackageTest, ReadsPartsInTheOrderOfTheFile) {
  Package package = MustOpen(WriteZip({{"b.txt", "second letter"}, {"a/a.txt", ""}}));
  EXPECT_EQ(package.part_names(), (std::vector<std::string>{"b.txt", "a/a.txt"}));
  EXPECT_EQ(package.Read("b.txt"), "second letter");
  EXPECT_EQ(package.Read("a/a.txt"), "");
  EXPECT_FALSE(package.Read("missing").has_value());
}

TEST_F(PackageTest, ReadsLargePartsInPieces) {
  std::string large;
  for (int i = 0; i < 200'000; ++i) {
    large += std::to_string(i);
  }
  Package package = MustOpen(WriteZip({{"a", large}}));
  std::string pieces;
  int count = 0;
  EXPECT_TRUE(package.ReadInPieces("a", [&](std::string_view piece) {
    pieces += piece;
    ++count;
    return true;
  }));
  EXPECT_EQ(pieces, large);
  EXPECT_GT(count, 1);
  EXPECT_FALSE(package.ReadInPieces("missing", [](std::string_view) { return true; }));
}

TEST_F(PackageTest, CopyChangesOnlyWhatWasAsked) {
  const std::string large(100'000, 'x');
  Package package = MustOpen(
      WriteZip({{"first", "1"}, {"changed", "old"}, {"removed", "2"}, {"unknown/part", large}}));
  const std::filesystem::path copy_path = folder() / "copy.3mf";
  ASSERT_FALSE(package.WriteCopy(copy_path,
                                 {{"changed", "new"}, {"removed", std::nullopt}, {"added", "3"}}));

  Package copy = MustOpen(copy_path);
  EXPECT_EQ(copy.part_names(),
            (std::vector<std::string>{"first", "changed", "unknown/part", "added"}));
  EXPECT_EQ(copy.Read("first"), "1");
  EXPECT_EQ(copy.Read("changed"), "new");
  EXPECT_EQ(copy.Read("unknown/part"), large);
  EXPECT_EQ(copy.Read("added"), "3");
  EXPECT_FALSE(std::filesystem::exists(folder() / "copy.3mf.tmp"));
}

TEST_F(PackageTest, OpensAndWritesFilesWithNonEnglishNames) {
  Package package = MustOpen(WriteZip({{"a", "1"}}));
  const std::filesystem::path path = folder() / std::filesystem::path(u8"模型 é.3mf");
  ASSERT_FALSE(package.WriteCopy(path, {}));
  EXPECT_EQ(MustOpen(path).Read("a"), "1");
}

TEST_F(PackageTest, AFailedCopyLeavesTheExistingFileAlone) {
  // Break the packed data, but not the list of parts at the end.
  std::string bytes = ReadBytes(WriteZip({{"a", std::string(10'000, 'x') + "end"}}));
  bytes[40] = static_cast<char>(bytes[40] ^ 0x55);
  Package package = MustOpen(WriteBytes(bytes));
  EXPECT_FALSE(package.Read("a").has_value());
  EXPECT_FALSE(package.ReadInPieces("a", [](std::string_view) { return true; }));

  const std::filesystem::path existing = folder() / "existing.3mf";
  std::ofstream(existing) << "precious";
  EXPECT_TRUE(package.WriteCopy(existing, {}).has_value());
  EXPECT_EQ(ReadBytes(existing), "precious");
  EXPECT_FALSE(std::filesystem::exists(folder() / "existing.3mf.tmp"));
}

TEST_F(PackageTest, RefusesNamesThatPointOutside) {
  const auto result = Package::Open(WriteZip({{"../../evil", "x"}}));
  EXPECT_EQ(std::get<PackageError>(result), PackageError::kUnsafeName);
}

TEST_F(PackageTest, RefusesTheSameNameTwice) {
  const auto result = Package::Open(WriteZip({{"a", "1"}, {"a", "2"}}));
  EXPECT_EQ(std::get<PackageError>(result), PackageError::kUnsafeName);
}

TEST_F(PackageTest, RefusesToUnpackMoreThanTheLimit) {
  const std::filesystem::path path =
      WriteZip({{"a", std::string(600, '0')}, {"b", std::string(600, '0')}});
  EXPECT_EQ(std::get<PackageError>(Package::Open(path, {.parts = 10, .unpacked_bytes = 1000})),
            PackageError::kTooLarge);
  EXPECT_EQ(std::get<PackageError>(Package::Open(path, {.parts = 1, .unpacked_bytes = 5000})),
            PackageError::kTooLarge);
  EXPECT_TRUE(
      std::holds_alternative<Package>(Package::Open(path, {.parts = 2, .unpacked_bytes = 1200})));
}

TEST_F(PackageTest, RefusesFilesThatAreNotPackages) {
  EXPECT_EQ(std::get<PackageError>(Package::Open(folder() / "missing.3mf")),
            PackageError::kCannotOpen);
  EXPECT_EQ(std::get<PackageError>(Package::Open(WriteBytes("solid not a zip"))),
            PackageError::kNotAZip);
  EXPECT_EQ(std::get<PackageError>(Package::Open(WriteBytes(""))), PackageError::kNotAZip);
}

TEST_F(PackageTest, SurvivesFilesThatWereCutOffOrChanged) {
  const std::string bytes = ReadBytes(WriteZip({{"a", "some text"}, {"b/c", "more text"}}));
  const auto read_everything = [](const std::filesystem::path& path) {
    auto result = Package::Open(path);
    if (auto* package = std::get_if<Package>(&result)) {
      for (const std::string& name : package->part_names()) {
        static_cast<void>(package->Read(name));
      }
    }
  };
  // Passes if nothing crashes. The sanitizers find reads outside a buffer.
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    read_everything(WriteBytes(std::string_view(bytes).substr(0, i)));
    std::string changed = bytes;
    changed[i] = static_cast<char>(changed[i] ^ 0xFF);
    read_everything(WriteBytes(changed));
  }
}

// .NET programs write small files like this too.
TEST_F(PackageTest, CopiesFromTheFormatForLargeFiles) {
  auto opened = Package::Open(WriteZip({{"a", "first"}, {"b", "second"}}, MZ_ZIP_FLAG_WRITE_ZIP64));
  ASSERT_TRUE(std::holds_alternative<Package>(opened));
  const std::filesystem::path copy = folder() / "copy.3mf";
  ASSERT_EQ(std::get<Package>(opened).WriteCopy(copy, {{"b", "changed"}}), std::nullopt);
  auto copied = Package::Open(copy);
  ASSERT_TRUE(std::holds_alternative<Package>(copied));
  EXPECT_EQ(std::get<Package>(copied).Read("a"), "first");
  EXPECT_EQ(std::get<Package>(copied).Read("b"), "changed");
}

TEST(IsSafePartNameTest, AcceptsOnlyRelativePathsInsideThePackage) {
  EXPECT_TRUE(IsSafePartName("3D/3dmodel.model"));
  EXPECT_TRUE(IsSafePartName("[Content_Types].xml"));
  EXPECT_TRUE(IsSafePartName("a/..b/c."));
  for (const std::string_view name :
       {"", "/a", "a/", "a//b", "..", "a/../b", "./a", "a\\b", "C:a"}) {
    EXPECT_FALSE(IsSafePartName(name)) << name;
  }
}

}  // namespace
}  // namespace mulciber
