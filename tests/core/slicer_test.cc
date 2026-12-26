#include "platform/slicer.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <vector>

namespace mulciber {
namespace {

TEST(SlicerTest, GivesTheFileToTheProgramAsOneArgument) {
  const std::filesystem::path program = "/some where/slicer";
  const std::filesystem::path file = "/my models/a \"b\" & c.3mf";
  const Command command = CommandToOpen(program, file);
  EXPECT_EQ(command.program, program);
  EXPECT_EQ(command.arguments, std::vector{file});
}

TEST(SlicerTest, AMacAppIsStartedByTheSystem) {
  const Command command = CommandToOpen("/Applications/BambuStudio.app", "/a.3mf");
  if (SystemName() == "macos") {
    EXPECT_EQ(command.program, "/usr/bin/open");
    EXPECT_EQ(command.arguments, (std::vector<std::filesystem::path>{
                                     "-a", "/Applications/BambuStudio.app", "/a.3mf"}));
  } else {
    EXPECT_EQ(command.arguments.size(), 1U);
  }
}

}  // namespace
}  // namespace mulciber
