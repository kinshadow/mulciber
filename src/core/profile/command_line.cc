#include "core/profile/command_line.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace mulciber {
namespace {

constexpr std::string_view kSpaces = " \t\r\n";

bool HasFilePlace(std::string_view text) { return text.find(kFilePlace) != std::string_view::npos; }

std::string InLowerCase(std::string_view text) {
  std::string result(text);
  std::ranges::transform(result, result.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return result;
}

}  // namespace

std::variant<CommandLine, CommandLineProblem> ReadCommandLine(std::string_view text) {
  std::vector<std::string> words;
  bool is_in_word = false;
  bool is_quoted = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (!is_quoted && kSpaces.find(c) != std::string_view::npos) {
      is_in_word = false;
      continue;
    }
    if (!is_in_word) {
      words.emplace_back();
      is_in_word = true;
    }
    if (c != '"') {
      words.back().push_back(c);
    } else if (is_quoted && i + 1 < text.size() && text[i + 1] == '"') {
      words.back().push_back('"');
      ++i;
    } else {
      is_quoted = !is_quoted;
    }
  }
  if (is_quoted) {
    return CommandLineProblem::kOpenQuote;
  }
  if (words.empty() || words.front().empty()) {
    return CommandLineProblem::kEmpty;
  }
  CommandLine result{std::move(words.front()), {}};
  words.erase(words.begin());
  result.arguments = std::move(words);
  if (HasFilePlace(result.program)) {
    return CommandLineProblem::kFileIsProgram;
  }
  if (StartsAShell(result.program)) {
    return CommandLineProblem::kStartsAShell;
  }
  if (std::ranges::none_of(result.arguments, HasFilePlace)) {
    return CommandLineProblem::kNoFile;
  }
  return result;
}

std::string CommandLineFor(std::string_view program) {
  std::string result;
  for (const char c : program) {
    result += c == '"' ? "\"\"" : std::string(1, c);
  }
  if (program.find_first_of(" \t\r\n\"") != std::string_view::npos) {
    result = '"' + result + '"';
  }
  return result + " " + std::string(kFilePlace);
}

bool StartsAShell(std::string_view program) {
  std::string name = InLowerCase(program.substr(program.find_last_of("/\\") + 1));
  // Windows ignores these at the end.
  name.erase(name.find_last_not_of(". ") + 1);
  if (name.ends_with(".bat") || name.ends_with(".cmd")) {
    return true;
  }
  if (name.ends_with(".exe")) {
    name.resize(name.size() - 4);
  }
  constexpr std::array<std::string_view, 9> kShells = {"cmd",  "powershell", "pwsh", "sh",  "bash",
                                                       "dash", "zsh",        "ksh",  "fish"};
  return std::ranges::find(kShells, name) != kShells.end();
}

CommandLine WithFile(const CommandLine& command, std::string_view file) {
  CommandLine result{command.program, {}};
  std::vector<std::string> others;
  const bool is_app = InLowerCase(command.program).ends_with(".app");
  for (const std::string& argument : command.arguments) {
    if (is_app && argument != kFilePlace) {
      others.push_back(argument);
    } else {
      result.arguments.push_back(argument);
    }
  }
  if (is_app) {
    result.program = "/usr/bin/open";
    result.arguments.insert(result.arguments.begin(), {"-a", command.program});
    if (!others.empty()) {
      // These are for the app.
      result.arguments.emplace_back("--args");
      result.arguments.insert(result.arguments.end(), others.begin(), others.end());
    }
  }
  // Last, so that nothing in the name of the file is replaced or split.
  for (std::string& argument : result.arguments) {
    for (std::size_t at = argument.find(kFilePlace); at != std::string::npos;
         at = argument.find(kFilePlace, at + file.size())) {
      argument.replace(at, kFilePlace.size(), file);
    }
  }
  return result;
}

}  // namespace mulciber
