#include "core/profile/command_line.h"

#include <gtest/gtest.h>

#include <string>
#include <variant>
#include <vector>

namespace mulciber {
namespace {

using Problem = CommandLineProblem;

CommandLine MustRead(std::string_view text) {
  const auto result = ReadCommandLine(text);
  const auto* const command = std::get_if<CommandLine>(&result);
  EXPECT_NE(command, nullptr) << text;
  return command != nullptr ? *command : CommandLine{};
}

void ExpectProblem(std::string_view text, Problem problem) {
  const auto result = ReadCommandLine(text);
  const auto* const found = std::get_if<Problem>(&result);
  ASSERT_NE(found, nullptr) << text;
  EXPECT_EQ(*found, problem) << text;
}

TEST(CommandLineTest, SplitsAtSpacesOutsideOfQuotes) {
  // MSVC misreads raw strings with a backslash inside of a macro.
  const std::string program = "C:\\Program Files\\OrcaSlicer\\orca-slicer.exe";
  EXPECT_EQ(MustRead('"' + program + "\" {file}"), (CommandLine{program, {"{file}"}}));
  EXPECT_EQ(MustRead("  flatpak\trun  com.example.App --name=\"a b\" \"\" {file}\n"),
            (CommandLine{"flatpak", {"run", "com.example.App", "--name=a b", "", "{file}"}}));
  // Nothing else is special.
  const CommandLine plain = MustRead(R"(/a\b $HOME * 'x y' ; {file} "1""2")");
  EXPECT_EQ(plain, (CommandLine{"/a\\b", {"$HOME", "*", "'x", "y'", ";", "{file}", "1\"2"}}));
}

TEST(CommandLineTest, SaysWhatIsWrong) {
  ExpectProblem("", Problem::kEmpty);
  ExpectProblem(" \t ", Problem::kEmpty);
  ExpectProblem("\"\" {file}", Problem::kEmpty);
  ExpectProblem("\"/a b {file}", Problem::kOpenQuote);
  ExpectProblem("/a b", Problem::kNoFile);
  ExpectProblem("{file}", Problem::kFileIsProgram);
  ExpectProblem("/a/{file} {file}", Problem::kFileIsProgram);
}

TEST(CommandLineTest, RefusesShells) {
  for (const char* const line :
       {"cmd /c x.exe {file}", R"(C:\Windows\System32\CMD.EXE /c {file})", "sh -c \"x {file}\"",
        "/bin/bash -c {file}", "powershell.exe {file}", R"("C:\a b\start.bat" {file})",
        R"(C:\start.Cmd {file})", "\"C:\\start.bat. \" {file}"}) {
    ExpectProblem(line, Problem::kStartsAShell);
  }
  for (const char* const program :
       {"/usr/bin/orca-slicer", "/opt/bash/slicer", "slicer.cmd.exe", "C:\\bat\\x.exe", "fisher"}) {
    EXPECT_FALSE(StartsAShell(program)) << program;
  }
}

TEST(CommandLineTest, TheLineForAProgramStartsThatProgram) {
  EXPECT_EQ(CommandLineFor("/usr/bin/orca-slicer"), "/usr/bin/orca-slicer {file}");
  for (const char* const program :
       {"/plain", "C:\\Program Files\\a.exe", "/with \"quotes\"/a", "/one\"quote", "/a\tb"}) {
    EXPECT_EQ(MustRead(CommandLineFor(program)), (CommandLine{program, {"{file}"}})) << program;
  }
}

TEST(CommandLineTest, AFileStaysOneArgumentWhateverItsNameIs) {
  const CommandLine command = MustRead("/slicer --open={file} {file} -x");
  for (const char* const file : {"/my models/a \"b\" & c.3mf", "/$(reboot); `reboot` | x.3mf",
                                 "/%PATH% ^ '.stl", "/{file}{file}.3mf", "/模型 é\n.3mf"}) {
    EXPECT_EQ(WithFile(command, file),
              (CommandLine{"/slicer", {std::string("--open=") + file, file, "-x"}}))
        << file;
  }
}

TEST(CommandLineTest, AMacAppIsOpenedByTheSystem) {
  const std::string app = "/Applications/UltiMaker Cura.app";
  EXPECT_EQ(WithFile(MustRead(CommandLineFor(app)), "/a.stl"),
            (CommandLine{"/usr/bin/open", {"-a", app, "/a.stl"}}));
  EXPECT_EQ(
      WithFile(MustRead("/Applications/X.app --new {file}"), "/a.stl"),
      (CommandLine{"/usr/bin/open", {"-a", "/Applications/X.app", "/a.stl", "--args", "--new"}}));
}

}  // namespace
}  // namespace mulciber
