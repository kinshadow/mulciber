#include "update/manifest.h"

#include <monocypher-ed25519.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <system_error>
#include <utility>

namespace mulciber {
namespace {

constexpr int kFormat = 1;
constexpr std::size_t kSignatureBytes = 64;
constexpr std::uint64_t kMaxPackageBytes = std::uint64_t{2} << 30;

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// It becomes part of an address and of a path.
bool IsPlainFileName(std::string_view name) {
  return !name.empty() && name.size() <= 100 && name.front() != '.' &&
         std::ranges::all_of(name, [](char c) {
           return IsDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' ||
                  c == '-' || c == '_';
         });
}

bool IsSha256(std::string_view text) {
  return text.size() == 64 &&
         std::ranges::all_of(text, [](char c) { return IsDigit(c) || (c >= 'a' && c <= 'f'); });
}

bool IsValid(const UpdatePackage& package) {
  return !package.system.empty() && !package.kind.empty() && IsPlainFileName(package.name) &&
         package.size > 0 && package.size <= kMaxPackageBytes && IsSha256(package.sha256);
}

}  // namespace

std::optional<Version> ParseVersion(std::string_view text) {
  constexpr std::size_t kMaxDigits = 6;
  std::array<int, 3> numbers{};
  for (std::size_t i = 0; i < numbers.size(); ++i) {
    const bool is_last = i + 1 == numbers.size();
    const std::size_t end = is_last ? text.size() : text.find('.');
    if (end == std::string_view::npos) {
      return std::nullopt;
    }
    const std::string_view digits = text.substr(0, end);
    if (digits.empty() || digits.size() > kMaxDigits || !std::ranges::all_of(digits, IsDigit)) {
      return std::nullopt;
    }
    std::from_chars(digits.data(), digits.data() + digits.size(), numbers.at(i));
    text.remove_prefix(is_last ? end : end + 1);
  }
  return Version{numbers[0], numbers[1], numbers[2]};
}

std::string ToText(const Version& version) {
  return std::to_string(version.release) + "." + std::to_string(version.feature) + "." +
         std::to_string(version.fix);
}

std::optional<Manifest> ParseManifest(std::string_view json) {
  try {
    const nlohmann::json root = nlohmann::json::parse(json);
    const std::optional<Version> version = ParseVersion(root.at("version").get<std::string>());
    if (root.at("format").get<int>() != kFormat || !version) {
      return std::nullopt;
    }
    Manifest result{
        .version = *version, .notes = root.at("notes").get<std::string>(), .packages = {}};
    for (const nlohmann::json& entry : root.at("packages")) {
      UpdatePackage package{.system = entry.at("system").get<std::string>(),
                            .kind = entry.at("kind").get<std::string>(),
                            .name = entry.at("name").get<std::string>(),
                            .size = entry.at("size").get<std::uint64_t>(),
                            .sha256 = entry.at("sha256").get<std::string>()};
      if (!IsValid(package)) {
        return std::nullopt;
      }
      result.packages.push_back(std::move(package));
    }
    return result;
  } catch (const nlohmann::json::exception&) {
    return std::nullopt;
  }
}

bool IsSigned(std::string_view message, std::string_view signature,
              std::span<const PublicKey> keys) {
  if (signature.size() != kSignatureBytes) {
    return false;
  }
  const std::vector<std::uint8_t> bytes(message.begin(), message.end());
  const std::vector<std::uint8_t> mark(signature.begin(), signature.end());
  return std::ranges::any_of(keys, [&](const PublicKey& key) {
    return crypto_ed25519_check(mark.data(), key.data(), bytes.data(), bytes.size()) == 0;
  });
}

}  // namespace mulciber
