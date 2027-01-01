#ifndef MULCIBER_CORE_PROFILE_COMMAND_LINE_H_
#define MULCIBER_CORE_PROFILE_COMMAND_LINE_H_

#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace mulciber {

// Starting a program with a file, by a line of text that the user can change. No shell ever reads
// it, so nothing in it or in the name of a file has a meaning to one.

// Stands for the file.
inline constexpr std::string_view kFilePlace = "{file}";

// In UTF-8.
struct CommandLine {
  std::string program;
  std::vector<std::string> arguments;

  friend bool operator==(const CommandLine&, const CommandLine&) = default;
};

enum class CommandLineProblem {
  kEmpty,
  kOpenQuote,
  kNoFile,         // kFilePlace isn't among the arguments.
  kFileIsProgram,  // It is in the name of the program.
  kStartsAShell,   // See StartsAShell().
};

// Splits a line at its spaces, except between double quotes. Two of those in a row stand for one
// inside quotes. Nothing else is special, so the paths of Windows stay as they are.
[[nodiscard]] std::variant<CommandLine, CommandLineProblem> ReadCommandLine(std::string_view text);

// The line that starts `program` with only the file.
[[nodiscard]] std::string CommandLineFor(std::string_view program);

// True for shells and for files that Windows gives to one. They would read the name of a file as a
// part of a command.
[[nodiscard]] bool StartsAShell(std::string_view program);

// What to start. An app of macOS is a folder, so the system has to open it.
[[nodiscard]] CommandLine WithFile(const CommandLine& command, std::string_view file);

}  // namespace mulciber

#endif  // MULCIBER_CORE_PROFILE_COMMAND_LINE_H_
