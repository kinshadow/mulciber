#ifndef MULCIBER_UPDATE_MANIFEST_H_
#define MULCIBER_UPDATE_MANIFEST_H_

#include <array>
#include <compare>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mulciber {

// Such as 1.2.3.
struct Version {
  int release = 0;
  int feature = 0;
  int fix = 0;

  friend auto operator<=>(const Version&, const Version&) = default;
};

// Exactly three numbers with dots between them, or nothing.
[[nodiscard]] std::optional<Version> ParseVersion(std::string_view text);
[[nodiscard]] std::string ToText(const Version& version);

struct UpdatePackage {
  std::string system;  // Such as "windows-x64".
  std::string kind;    // "installer" or "portable".
  std::string name;    // Of the file. Has no folder.
  std::uint64_t size = 0;
  std::string sha256;  // 64 digits, in small letters.
};

// What update.json says about a release.
struct Manifest {
  Version version;
  std::string notes;  // In Markdown.
  std::vector<UpdatePackage> packages;
};

// Nothing if anything in it is missing or not as expected. Check its signature first.
[[nodiscard]] std::optional<Manifest> ParseManifest(std::string_view json);

using PublicKey = std::array<std::uint8_t, 32>;

// Whether `signature` is an Ed25519 signature of `message` by any of the keys.
[[nodiscard]] bool IsSigned(std::string_view message, std::string_view signature,
                            std::span<const PublicKey> keys);

}  // namespace mulciber

#endif  // MULCIBER_UPDATE_MANIFEST_H_
