#include "platform/slicer.h"

#include <gtest/gtest.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string_view>

namespace mulciber {
namespace {

namespace fs = std::filesystem;

class SlicerTest : public testing::Test {
 protected:
  SlicerTest() : folder_(fs::path(testing::TempDir()) / "mulciber slicers") {
    fs::remove_all(folder_);
  }
  ~SlicerTest() override {
    std::error_code error;
    fs::remove_all(folder_, error);
  }
  SlicerTest(const SlicerTest&) = delete;
  SlicerTest& operator=(const SlicerTest&) = delete;

  void Add(const fs::path& file) const {
    fs::create_directories((folder_ / file).parent_path());
    std::ofstream(folder_ / file) << "x";
  }

  fs::path folder_;
};

TEST_F(SlicerTest, FindsTheNewestVersion) {
  constexpr std::array<std::string_view, 2> kNames = {"New.exe", "Old.exe"};
  EXPECT_EQ(FindNewestVersion(folder_, "Cura ", kNames), std::nullopt);
  Add("Cura 5.9.1/New.exe");
  Add("Cura 5.10.0/New.exe");
  Add("Cura 4.13/Old.exe");
  // Not these.
  Add("Cura 6.0/readme.txt");
  Add("Cura 7 beta/New.exe");
  Add("Cura/New.exe");
  Add("Other 8.0/New.exe");
  EXPECT_EQ(FindNewestVersion(folder_, "Cura ", kNames), folder_ / "Cura 5.10.0" / "New.exe");
  fs::remove_all(folder_ / "Cura 5.10.0");
  fs::remove_all(folder_ / "Cura 5.9.1");
  EXPECT_EQ(FindNewestVersion(folder_, "Cura ", kNames), folder_ / "Cura 4.13" / "Old.exe");
}

}  // namespace
}  // namespace mulciber
