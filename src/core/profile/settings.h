#ifndef MULCIBER_CORE_PROFILE_SETTINGS_H_
#define MULCIBER_CORE_PROFILE_SETTINGS_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/document/document.h"
#include "core/input/input_map.h"
#include "core/input/scrolling.h"
#include "core/mesh_ops/runner/repair_script.h"
#include "core/view/view_colors.h"
#include "core/view/view_style.h"

namespace mulciber {

enum class Appearance { kSystem, kLight, kDark };

// How lengths are shown and typed. Everything else is in millimeters.
enum class LengthUnit { kMillimeters, kInches };

// What the camera turns around (VI10).
enum class OrbitCenter { kSelectionThenPointer, kPointer, kView };

// Movements go in steps of this many millimeters or degrees, up to kMaximumSnapStep. 0 means that
// any amount is possible.
struct SnapStep {
  double value = 0;

  friend bool operator==(const SnapStep&, const SnapStep&) = default;
};
inline constexpr double kMaximumSnapStep = 90;

// What is added to the width of holes for screws, in millimeters, up to kMaximumHoleAllowance.
struct HoleAllowance {
  double value = 0.2;

  friend bool operator==(const HoleAllowance&, const HoleAllowance&) = default;
};
inline constexpr double kMaximumHoleAllowance = 2;

// Faces that look down and are flatter than this need support. In degrees between them and the
// ground, from kMinimumOverhangAngle to kMaximumOverhangAngle.
struct OverhangAngle {
  double degrees = 30;

  friend bool operator==(const OverhangAngle&, const OverhangAngle&) = default;
};
inline constexpr double kMinimumOverhangAngle = 1;
inline constexpr double kMaximumOverhangAngle = 89;

// Walls that are thinner than this are marked. In millimeters, from kMinimumThinWall to
// kMaximumThinWall. At first, two lines of a usual nozzle.
struct ThinWall {
  double mm = 0.8;

  friend bool operator==(const ThinWall&, const ThinWall&) = default;
};
inline constexpr double kMinimumThinWall = 0.05;
inline constexpr double kMaximumThinWall = 20;

struct ControlSettings {
  OrbitCenter orbit_center = OrbitCenter::kSelectionThenPointer;
  // From kMinimumSpeed to kMaximumSpeed. 1 is the usual one.
  double orbit_speed = 1;
  double pan_speed = 1;
  double zoom_speed = 1;
  bool reverse_orbit_horizontal = false;
  bool reverse_orbit_vertical = false;
  bool reverse_pan = false;
  bool reverse_zoom = false;
  ScrollMeans scroll_means = ScrollMeans::kDetect;
  CustomInputs inputs;

  friend bool operator==(const ControlSettings&, const ControlSettings&) = default;
};

inline constexpr double kMinimumSpeed = 0.1;
inline constexpr double kMaximumSpeed = 10;

inline constexpr int kMinimumUndoMemory = 64;
inline constexpr int kMaximumUndoMemory = 65536;

// Whether to look for a new version once a day. kAsk means that the user hasn't said it yet (UP2).
enum class CheckForUpdates { kAsk, kNo, kYes };

// Previews come more often, and are less tested.
enum class UpdateChannel { kStable, kPreview };

struct UpdateSettings {
  CheckForUpdates check = CheckForUpdates::kAsk;
  // There are only previews before 1.0.
  UpdateChannel channel = UpdateChannel::kPreview;
  bool download = false;        // Without asking. Installing always asks.
  std::string skipped_version;  // One that the user doesn't want to hear of, such as "1.2.3".

  friend bool operator==(const UpdateSettings&, const UpdateSettings&) = default;
};

// What a slicer gets. The numbers are used in the user interface.
enum class SlicerFile {
  kProject,   // The saved file, with everything that is only for Bambu Studio.
  kPlain3mf,  // Without that, and with its holes cut.
  kStl,
};

// One of a slicer's, such as "orcaslicer", or empty for the usual one.
struct SlicerId {
  std::string text;

  friend bool operator==(const SlicerId&, const SlicerId&) = default;
};
// For the user's own program.
inline constexpr const char* kOwnSlicer = "custom";

struct SlicerName {
  std::string text;

  friend bool operator==(const SlicerName&, const SlicerName&) = default;
};

// What the user changed about a slicer.
struct SlicerCommand {
  std::string line;  // For ReadCommandLine(), in UTF-8, or empty for the usual one.
  std::optional<SlicerFile> file = {};

  friend bool operator==(const SlicerCommand&, const SlicerCommand&) = default;
};

// The program that models are opened in.
struct SlicerSettings {
  // If it is empty, the user hasn't chosen one from the list. Then it is their own program if there
  // is a command for that, and otherwise Bambu Studio.
  SlicerId use;
  SlicerName own_name = {};  // Of their own program, or empty for that of its file.
  // By the system, which is "windows", "macos" or "linux", and the ID of the slicer.
  std::map<std::pair<std::string, std::string>, SlicerCommand> commands = {};

  friend bool operator==(const SlicerSettings&, const SlicerSettings&) = default;
};

// By the ID of a plugin, or by a file name extension.
struct PluginSettings {
  std::map<std::string, bool, std::less<>> enabled = {};  // Those that aren't in it are.
  // If several plugins can do it, which one does.
  std::map<std::string, std::string, std::less<>> to_open = {};
  std::map<std::string, std::string, std::less<>> to_export = {};

  friend bool operator==(const PluginSettings&, const PluginSettings&) = default;
};

// Of the object list, in pixels, from kMinimumListWidth to kMaximumListWidth. 0 means that it has
// only pictures, and is as wide as they are (SE8).
struct ListWidth {
  int pixels = 280;

  friend bool operator==(const ListWidth&, const ListWidth&) = default;
};
inline constexpr int kMinimumListWidth = 240;
inline constexpr int kMaximumListWidth = 800;

// In MiB. 0 means that there is no limit.
struct RepairMemory {
  int mib = 0;

  friend bool operator==(const RepairMemory&, const RepairMemory&) = default;
};
inline constexpr int kMinimumRepairMemory = 256;
inline constexpr int kMaximumRepairMemory = 1 << 20;

struct RepairSettings {
  RepairMemory memory_limit;
  bool warn_about_memory = true;  // Before using more than is free.
  bool show_progress = true;      // On the model.
  // Those that the user made, by their names. A step may be unknown to this version.
  std::map<std::string, RepairScript, std::less<>> scripts = {};

  friend bool operator==(const RepairSettings&, const RepairSettings&) = default;
};

// At the edge of a plate or between objects, up to kMaximumPlateDistance millimeters.
struct PlateDistance {
  double mm = 5;

  friend bool operator==(const PlateDistance&, const PlateDistance&) = default;
};
inline constexpr double kMaximumPlateDistance = 100;

// Between the lines of a grid, from kMinimumGridStep to kMaximumGridStep millimeters.
struct GridStep {
  double mm = 10;

  friend bool operator==(const GridStep&, const GridStep&) = default;
};
inline constexpr double kMinimumGridStep = 1;
inline constexpr double kMaximumGridStep = 1000;

// Such as "#1a2b3c", or empty for the usual one.
struct CustomColor {
  std::string text;

  friend bool operator==(const CustomColor&, const CustomColor&) = default;
};

// The colors to choose from where there are no filaments, such as "#1a2b3c". None for the usual
// ones.
struct ColorList {
  std::vector<std::string> colors;

  friend bool operator==(const ColorList&, const ColorList&) = default;
};
inline constexpr std::size_t kMaximumColors = 64;

// Light and dark have their own.
struct ViewColorSettings {
  ForEachViewColor<CustomColor> light = {};
  ForEachViewColor<CustomColor> dark = {};

  friend bool operator==(const ViewColorSettings&, const ViewColorSettings&) = default;
};

struct PlateSettings {
  Bed default_bed = {};                                   // Of new documents.
  std::map<std::string, Bed, std::less<>> own_beds = {};  // By the names that the user gave them.
  PlateDistance margin;
  PlateDistance gap;
  bool add_plates = true;  // When arranging, if one isn't enough.
  // How plates look.
  bool show_grid = true;
  GridStep grid_step;
  bool show_names = true;
  bool show_size = true;
  bool show_height = false;
  CustomColor color;

  friend bool operator==(const PlateSettings&, const PlateSettings&) = default;
};

// Two ways to look at the same document: on its plates, or on an endless ground.
enum class ViewMode { kPreview, kDesign };

// Where the numbers of design begin, on the first plate.
enum class GroundOrigin { kCorner, kMiddle };

// The step of the endless grid in millimeters. 0 means that it follows the zoom.
struct GroundStep {
  double mm = 0;

  friend bool operator==(const GroundStep&, const GroundStep&) = default;
};
inline constexpr double kMinimumGroundStep = 0.01;
inline constexpr double kMaximumGroundStep = 1000;

struct GroundSettings {
  bool show_grid = true;
  bool show_axes = true;
  bool show_labels = true;
  bool show_origin = true;
  GroundStep step;
  // Upright grids through the origin, seen from the front and from the side.
  bool show_front_grid = false;
  bool show_side_grid = false;
  GroundOrigin origin = GroundOrigin::kCorner;

  friend bool operator==(const GroundSettings&, const GroundSettings&) = default;
};

// What surfaces inside a cut look like. In the order of PaintingChoice::NewSurfaces.
enum class CutSurfaces { kObject, kCutter, kFilament };

// Of a project, counted from 1 to kMaximumFilament.
struct FilamentNumber {
  int number = 1;

  friend bool operator==(const FilamentNumber&, const FilamentNumber&) = default;
};
inline constexpr int kMaximumFilament = 1000;

// For merging, subtracting, intersecting and splitting.
struct CuttingSettings {
  bool keeps_painting = true;
  CutSurfaces surfaces = CutSurfaces::kObject;
  FilamentNumber filament;  // For kFilament.

  friend bool operator==(const CuttingSettings&, const CuttingSettings&) = default;
};

// Everything that the user can configure. The defaults are those of a new user.
struct Settings {
  Appearance appearance = Appearance::kSystem;
  LengthUnit units = LengthUnit::kMillimeters;
  bool show_faults = true;
  bool show_dimensions = true;  // Measurements that were kept.
  bool show_cube = true;
  bool show_tool_names = true;  // Below the icons of the toolbar.
  bool show_tooltips = true;
  ListWidth list_width;
  ViewStyle view_style = ViewStyle::kShaded;
  Shading shading = Shading::kFlat;
  Projection projection = Projection::kPerspective;
  OverhangAngle overhang_angle;
  ThinWall thin_wall;
  int undo_memory_mib = 1024;  // From kMinimumUndoMemory to kMaximumUndoMemory.
  RepairSettings repair;
  SnapStep snap_distance_mm{1};
  SnapStep snap_angle_degrees{15};
  ControlSettings controls;
  UpdateSettings updates;
  PluginSettings plugins;
  PlateSettings plates;
  ViewMode view_mode = ViewMode::kPreview;
  GroundSettings ground;
  ColorList colors;
  ViewColorSettings view_colors;
  bool snaps_to_objects = true;  // When moving, to the sides and middles of others.
  bool snaps_to_grid = false;    // When moving, instead of going in steps.
  CuttingSettings cutting;
  HoleAllowance hole_allowance;
  SlicerSettings slicer;

  friend bool operator==(const Settings&, const Settings&) = default;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_PROFILE_SETTINGS_H_
