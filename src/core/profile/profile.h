#ifndef MULCIBER_CORE_PROFILE_PROFILE_H_
#define MULCIBER_CORE_PROFILE_PROFILE_H_

#include <filesystem>
#include <optional>
#include <set>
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
  kNotAProfile,  // Or a damaged one.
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

// Reads a profile without changing any file.
[[nodiscard]] std::variant<Profile, ProfileError> ReadProfile(const std::filesystem::path& path);

// `theirs`, with the changes between `base` and `mine`.
[[nodiscard]] Settings Merge(const Settings& base, const Settings& mine, const Settings& theirs);

// Groups of settings that can be exported, imported and reset by themselves.
enum class ProfileSection {
  kGeneral,
  kView,
  kSnapping,
  kPlates,
  kMovement,  // Of the view.
  kInputs,    // Which input starts which action.
  kPlugins,   // Which are on, and which opens what.
  kSlicer,
  kRepairScripts,
};
using ProfileSections = std::set<ProfileSection>;
[[nodiscard]] const ProfileSections& AllProfileSections();

// `base`, with these groups from `source`.
[[nodiscard]] Settings WithSections(Settings base, const Settings& source,
                                    const ProfileSections& sections);

// Writes a profile with only these groups. Other than the profile in use, it has every setting of
// them, except for inputs that are the default. False if that fails.
[[nodiscard]] bool ExportProfile(const std::filesystem::path& path, const Settings& settings,
                                 const ProfileSections& sections);

struct ImportedProfile {
  ProfileSections sections;  // That the file says something about.
  std::vector<ProfileNote> notes;
  std::string text;  // The file itself.
};
[[nodiscard]] std::variant<ImportedProfile, ProfileError> ReadProfileToImport(
    const std::filesystem::path& path);

// `current`, with everything that the file has. An input that it gives to an action is taken from
// the action that has it. With `resets_others`, what the file doesn't have gets its default.
[[nodiscard]] Settings ImportInto(const Settings& current, const ImportedProfile& imported,
                                  bool resets_others);

struct SettingChange {
  ProfileSection section = ProfileSection::kGeneral;
  std::string id;  // Such as "view/style", "slicer/<system>/<slicer>",
                   // "plugin/<ID>", "open/<extension>",
                   // "export/<extension>", "plate/default", "plate/own/<name>", "script/<name>", or
                   // the ID of an action.
  // As in the file, except for plates, which have their size and then "round" and "blocked" if they
  // are that. Scripts have their steps, such as "stitch distance=0.05". Slicers
  // have their command line and what they get. Only inputs, plates, scripts and slicers can be
  // several. They and plugins can be none.
  std::vector<std::string> before;
  std::vector<std::string> after;

  friend bool operator==(const SettingChange&, const SettingChange&) = default;
};

// What is different. For inputs, that is what they do, so also an action that loses its default to
// another one is in it.
[[nodiscard]] std::vector<SettingChange> Differences(const Settings& before, const Settings& after);

}  // namespace mulciber

#endif  // MULCIBER_CORE_PROFILE_PROFILE_H_
