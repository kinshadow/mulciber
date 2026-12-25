#ifndef MULCIBER_CORE_PROFILE_PROFILE_H_
#define MULCIBER_CORE_PROFILE_PROFILE_H_

#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/profile/settings.h"

namespace mulciber {

// The user profile is one XML file, described in docs/user-profile.md. Nothing here throws.

enum class ProfileSource { kCommandLine, kEnvironment, kStandard };

enum class ProfileError {
  kRelativePath,
  kNotReachable,  // Such as an unplugged drive.
  kCannotRead,
  kCannotWrite,
};

// Where a profile may be. The first that is given wins.
struct ProfilePlaces {
  std::optional<std::filesystem::path> command_line;
  std::optional<std::filesystem::path> environment;  // An empty path counts as not given.
  std::filesystem::path standard_folder;             // Made if it is missing.
};

struct ProfileLocation {
  std::filesystem::path path;  // As given, if there is an error.
  ProfileSource source = ProfileSource::kStandard;
  std::optional<ProfileError> error;
};

[[nodiscard]] ProfileLocation FindProfile(const ProfilePlaces& places);

// Something in the file that isn't understood. The default is used, and the file keeps it.
struct ProfileNote {
  std::string place;  // Such as "controls/orbit speed".
  std::string value;

  friend bool operator==(const ProfileNote&, const ProfileNote&) = default;
};

struct Profile {
  Settings settings;
  std::vector<ProfileNote> notes;
  // Changes can be used but not saved.
  bool is_read_only = false;
  // The file was damaged. The settings are those of the earlier copy, or else the defaults.
  bool was_damaged = false;
  // Where the damaged file is now. Nothing if it couldn't be moved, which makes this read-only.
  std::optional<std::filesystem::path> damaged_file;
};

// Reads a profile, or makes one if the file is missing. Moves a damaged file out of the way and
// goes on with the earlier copy.
[[nodiscard]] std::variant<Profile, ProfileError> OpenProfile(const std::filesystem::path& path);

// Writes what differs between `before` and `after` to the file, and keeps the rest of it, even if
// something else changed it since. Returns what the file has now. Keeps an earlier copy beside it,
// with ".bak" added to the name.
[[nodiscard]] std::variant<Profile, ProfileError> SaveProfile(const std::filesystem::path& path,
                                                              const Settings& before,
                                                              const Settings& after);

}  // namespace mulciber

#endif  // MULCIBER_CORE_PROFILE_PROFILE_H_
