// Experiment S2 of docs/roadmap.md: writes a copy of a Bambu Studio project in which the first
// object is 10 mm further to the right, and everything else is the same. Then open the copy in
// Bambu Studio, and check that it shows no warning and keeps all settings.
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/io/package.h"

namespace {

using mulciber::Package;

// Changes only the characters of one number, or returns nothing if the text isn't as expected.
std::optional<std::string> MoveFirstItem(std::string model) {
  constexpr std::string_view kTransform = "transform=\"";
  const std::size_t item = model.find("<item ", model.find("<build"));
  const std::size_t item_end = model.find('>', item);
  std::size_t start = model.find(kTransform, item);
  if (item_end == std::string::npos || start == std::string::npos || start > item_end) {
    return std::nullopt;
  }
  start += kTransform.size();
  const std::size_t end = model.find('"', start);
  std::istringstream input(model.substr(start, end - start));
  std::vector<std::string> numbers;
  for (std::string number; input >> number;) {
    numbers.push_back(number);
  }
  if (numbers.size() != 12) {
    return std::nullopt;
  }
  std::ostringstream moved;
  moved.precision(9);
  moved << std::strtod(numbers[9].c_str(), nullptr) + 10;
  numbers[9] = moved.str();
  std::string transform;
  for (const std::string& number : numbers) {
    transform += (transform.empty() ? "" : " ") + number;
  }
  return model.replace(start, end - start, transform);
}

int Run(const std::filesystem::path& input, const std::filesystem::path& output) {
  constexpr const char* kModel = "3D/3dmodel.model";
  auto opened = Package::Open(input);
  if (!std::holds_alternative<Package>(opened)) {
    std::cerr << "can't open the project\n";
    return 1;
  }
  auto& package = std::get<Package>(opened);
  auto model = package.Read(kModel);
  auto moved = model ? MoveFirstItem(*std::move(model)) : std::nullopt;
  if (!moved) {
    std::cerr << "found no object that can be moved\n";
    return 1;
  }
  if (std::filesystem::exists(output)) {
    std::cerr << "the output file exists already\n";
    return 1;
  }
  if (package.WriteCopy(output, {{kModel, std::move(moved)}})) {
    std::cerr << "can't write the copy\n";
    return 1;
  }
  std::cout << "moved the first object by 10 mm, and copied " << package.part_names().size() - 1
            << " other parts unchanged\n";
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::cerr << "usage: rewrite_project <project.3mf> <new file.3mf>\n";
    return 2;
  }
  try {
    return Run(argv[1], argv[2]);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
