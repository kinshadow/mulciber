#include "platform/update_install.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <vector>

namespace mulciber {
namespace {

using Arguments = std::vector<std::filesystem::path>;

TEST(UpdateInstallTest, StartsTheNewVersionOnlyIfAsked) {
  EXPECT_EQ(CommandToInstall("/a/setup.exe", false, "/b.3mf").arguments,
            (Arguments{"/SILENT", "/NORESTART", "/UPDATE=1"}));
  EXPECT_EQ(CommandToInstall("/a/setup.exe", true, std::nullopt).arguments,
            (Arguments{"/SILENT", "/NORESTART", "/UPDATE=1", "/STARTAPP=1"}));
  EXPECT_EQ(CommandToInstall("/a/setup.exe", true, "/my models/b.3mf").arguments,
            (Arguments{"/SILENT", "/NORESTART", "/UPDATE=1", "/STARTAPP=1",
                       "/OPENFILE=/my models/b.3mf"}));
}

TEST(UpdateInstallTest, AFileBesideTheAppTurnsUpdatesOff) {
  const std::filesystem::path folder =
      std::filesystem::path(testing::TempDir()) / "mulciber_update_install";
  std::filesystem::create_directories(folder);
  EXPECT_FALSE(AreUpdatesTurnedOff(folder));
  std::ofstream(folder / "no-updates").close();
  EXPECT_TRUE(AreUpdatesTurnedOff(folder));
  std::filesystem::remove_all(folder);
}

TEST(UpdateInstallTest, ACopyThatWasUnpackedByHandIsNotReplaced) {
  EXPECT_FALSE(CanInstallOver(testing::TempDir()));
}

}  // namespace
}  // namespace mulciber
