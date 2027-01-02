#ifndef MULCIBER_UI_USER_SETTINGS_H_
#define MULCIBER_UI_USER_SETTINGS_H_

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QtQmlIntegration>
#include <functional>
#include <map>
#include <optional>
#include <string>

#include "core/input/input_map.h"
#include "core/io/project_writer.h"
#include "core/profile/profile.h"

class QJSEngine;
class QQmlEngine;

namespace mulciber {

// The user's settings, for QML and for the rest of ui/. Until Open() is called, they are the
// defaults and aren't saved. Changes are saved after a short pause, and when the app quits.
class UserSettings : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  // A number from mulciber::Appearance.
  Q_PROPERTY(int appearance READ appearance WRITE setAppearance NOTIFY changed)
  // A number from mulciber::LengthUnit, its short name, and how many millimeters it has.
  Q_PROPERTY(int units READ units WRITE setUnits NOTIFY unitsChanged)
  Q_PROPERTY(QString unitName READ unitName NOTIFY unitsChanged)
  Q_PROPERTY(double unitMillimeters READ unitMillimeters NOTIFY unitsChanged)
  // Enough decimals of that unit for a hundredth of a millimeter or so.
  Q_PROPERTY(int unitDecimals READ unitDecimals NOTIFY unitsChanged)
  Q_PROPERTY(bool showToolNames READ showToolNames WRITE setShowToolNames NOTIFY changed)
  Q_PROPERTY(bool showTooltips READ showTooltips WRITE setShowTooltips NOTIFY changed)
  // Of the object list, in pixels. 0 means that it has only pictures.
  Q_PROPERTY(int listWidth READ listWidth WRITE setListWidth NOTIFY changed)
  Q_PROPERTY(double thinWall READ thinWall WRITE setThinWall NOTIFY changed)  // In millimeters.
  Q_PROPERTY(double overhangAngle READ overhangAngle WRITE setOverhangAngle NOTIFY changed)
  Q_PROPERTY(bool showCube READ showCube WRITE setShowCube NOTIFY changed)
  Q_PROPERTY(bool showFaults READ showFaults WRITE setShowFaults NOTIFY changed)
  Q_PROPERTY(bool showDimensions READ showDimensions WRITE setShowDimensions NOTIFY changed)
  // A number from mulciber::ViewStyle.
  Q_PROPERTY(int viewStyle READ viewStyle WRITE setViewStyle NOTIFY changed)
  Q_PROPERTY(bool smoothShading READ smoothShading WRITE setSmoothShading NOTIFY changed)
  Q_PROPERTY(bool orthographic READ orthographic WRITE setOrthographic NOTIFY changed)
  // Whether the document is shown on an endless ground instead of plates, and how that looks.
  Q_PROPERTY(bool designMode READ designMode WRITE setDesignMode NOTIFY changed)
  Q_PROPERTY(bool showGroundGrid READ showGroundGrid WRITE setShowGroundGrid NOTIFY changed)
  Q_PROPERTY(bool showAxes READ showAxes WRITE setShowAxes NOTIFY changed)
  Q_PROPERTY(bool showAxisLabels READ showAxisLabels WRITE setShowAxisLabels NOTIFY changed)
  Q_PROPERTY(bool showOrigin READ showOrigin WRITE setShowOrigin NOTIFY changed)
  Q_PROPERTY(bool showFrontGrid READ showFrontGrid WRITE setShowFrontGrid NOTIFY changed)
  Q_PROPERTY(bool showSideGrid READ showSideGrid WRITE setShowSideGrid NOTIFY changed)
  // In millimeters. 0 follows the zoom.
  Q_PROPERTY(double groundStep READ groundStep WRITE setGroundStep NOTIFY changed)
  // Or else in the corner of the first plate.
  Q_PROPERTY(bool originInMiddle READ originInMiddle WRITE setOriginInMiddle NOTIFY changed)
  // Whether moving goes to the lines of the grid instead of in steps.
  Q_PROPERTY(bool snapsToObjects READ snapsToObjects WRITE setSnapsToObjects NOTIFY changed)
  Q_PROPERTY(bool snapsToGrid READ snapsToGrid WRITE setSnapsToGrid NOTIFY changed)
  // How much memory undo steps may need.
  Q_PROPERTY(int undoMemoryMib READ undoMemoryMib WRITE setUndoMemoryMib NOTIFY undoMemoryChanged)
  Q_PROPERTY(int minimumUndoMemoryMib READ minimumUndoMemoryMib CONSTANT)
  Q_PROPERTY(int maximumUndoMemoryMib READ maximumUndoMemoryMib CONSTANT)
  // How much memory a repair may need, or 0 for any amount.
  Q_PROPERTY(int repairMemoryMib READ repairMemoryMib WRITE setRepairMemoryMib NOTIFY changed)
  Q_PROPERTY(int minimumRepairMemoryMib READ minimumRepairMemoryMib CONSTANT)
  // As much as this computer has.
  Q_PROPERTY(int maximumRepairMemoryMib READ maximumRepairMemoryMib CONSTANT)
  Q_PROPERTY(bool warnAboutRepairMemory READ warnAboutRepairMemory WRITE setWarnAboutRepairMemory
                 NOTIFY changed)
  Q_PROPERTY(bool showRepairs READ showRepairs WRITE setShowRepairs NOTIFY changed)
  // The steps for moving, in millimeters, and turning, in degrees. 0 turns snapping off.
  Q_PROPERTY(double snapDistance READ snapDistance WRITE setSnapDistance NOTIFY changed)
  Q_PROPERTY(double snapAngle READ snapAngle WRITE setSnapAngle NOTIFY changed)
  // A number from mulciber::OrbitCenter.
  Q_PROPERTY(int orbitCenter READ orbitCenter WRITE setOrbitCenter NOTIFY changed)
  Q_PROPERTY(double orbitSpeed READ orbitSpeed WRITE setOrbitSpeed NOTIFY changed)
  Q_PROPERTY(double panSpeed READ panSpeed WRITE setPanSpeed NOTIFY changed)
  Q_PROPERTY(double zoomSpeed READ zoomSpeed WRITE setZoomSpeed NOTIFY changed)
  Q_PROPERTY(bool reverseOrbitHorizontal READ reverseOrbitHorizontal WRITE setReverseOrbitHorizontal
                 NOTIFY changed)
  Q_PROPERTY(bool reverseOrbitVertical READ reverseOrbitVertical WRITE setReverseOrbitVertical
                 NOTIFY changed)
  Q_PROPERTY(bool reversePan READ reversePan WRITE setReversePan NOTIFY changed)
  Q_PROPERTY(bool reverseZoom READ reverseZoom WRITE setReverseZoom NOTIFY changed)
  // A number from mulciber::ScrollMeans.
  Q_PROPERTY(int scrollMeans READ scrollMeans WRITE setScrollMeans NOTIFY changed)
  // True if the application's palette was chosen here, because the system can't change its own.
  // Controls don't follow that palette by themselves.
  Q_PROPERTY(bool usesOwnPalette READ usesOwnPalette NOTIFY changed)

  // Whether to look for updates, and whether the user has said so.
  Q_PROPERTY(bool checkForUpdates READ checkForUpdates WRITE setCheckForUpdates NOTIFY changed)
  Q_PROPERTY(bool saidWhetherToCheck READ saidWhetherToCheck NOTIFY changed)
  Q_PROPERTY(bool offerPreviews READ offerPreviews WRITE setOfferPreviews NOTIFY changed)
  Q_PROPERTY(bool downloadUpdates READ downloadUpdates WRITE setDownloadUpdates NOTIFY changed)

  // The file in use, with the separators of the system. Empty if there is none.
  Q_PROPERTY(QString path READ path NOTIFY stateChanged)
  // Why it is this file.
  Q_PROPERTY(QString pathReason READ pathReason NOTIFY stateChanged)
  // Whether changes are saved, in words.
  Q_PROPERTY(QString state READ state NOTIFY stateChanged)
  // Entries of the file that aren't understood.
  Q_PROPERTY(QStringList notes READ notes NOTIFY stateChanged)
  // Why the file can't be used, or empty. The user has to choose retry() or useDefaults().
  Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
  // Something to tell the user once, or empty.
  Q_PROPERTY(QString notice READ notice NOTIFY stateChanged)

 public:
  // Needs an application, which owns it.
  static UserSettings& Instance();
  // For the QML engine.
  static UserSettings* create(QQmlEngine* engine, QJSEngine* script_engine);

  // `command_line` is the path given there, if any. The other places are the usual ones.
  void OpenAtStart(const std::optional<QString>& command_line);
  void Open(ProfilePlaces places);
  // Saves now what isn't saved yet.
  void Flush();

  const Settings& settings() const { return settings_; }
  const InputMap& input_map() const { return input_map_; }
  // Changes everything that is different, as if the user had done it one by one.
  void SetAll(const Settings& settings);
  void SetInputs(const CustomInputs& inputs);
  // For this system. An empty one goes back to the default.
  void SetSlicer(const SlicerSettings& slicer);
  void SetPlugins(const PluginSettings& plugins);
  void SetPlates(const PlateSettings& plates);
  void SetRepairScripts(const std::map<std::string, RepairScript, std::less<>>& scripts);
  void SetColors(const ColorList& colors);
  void SetViewColors(const ViewColorSettings& colors);
  // A version that shouldn't be offered any more.
  void SetSkippedVersion(const std::string& version);

  int appearance() const { return static_cast<int>(settings_.appearance); }
  void setAppearance(int value);
  bool usesOwnPalette() const { return uses_own_palette_; }
  // Dark or light until the app closes, whatever `appearance` says. Setting that ends it.
  Q_INVOKABLE void showForNow(bool dark);
  int units() const { return static_cast<int>(settings_.units); }
  void setUnits(int value);
  QString unitName() const;
  double unitMillimeters() const { return settings_.units == LengthUnit::kInches ? 25.4 : 1; }
  int unitDecimals() const { return settings_.units == LengthUnit::kInches ? 3 : 2; }
  // In the user's language, and without "-0.00".
  static QString FormatNumber(double value, int decimals);
  // In that unit, without and with its name.
  QString LengthNumber(double millimeters) const;
  QString LengthText(double millimeters) const;
  // With one more digit.
  QString SmallLengthText(double millimeters) const;
  QString AreaText(double square_mm) const;
  // In cubic inches, or in millimeters or centimeters, whichever is easier to read.
  QString VolumeText(double cubic_mm) const;
  bool showCube() const { return settings_.show_cube; }
  void setShowCube(bool value);
  double overhangAngle() const { return settings_.overhang_angle.degrees; }
  void setOverhangAngle(double degrees);
  double thinWall() const { return settings_.thin_wall.mm; }
  void setThinWall(double millimeters);
  bool showTooltips() const { return settings_.show_tooltips; }
  void setShowTooltips(bool value);
  int listWidth() const { return settings_.list_width.pixels; }
  void setListWidth(int value);
  // The width that the list gets if the user wants `wanted`.
  Q_INVOKABLE static int fittingListWidth(double wanted);
  // The next one up or down, for the keyboard.
  Q_INVOKABLE static int nextListWidth(int width, bool wider);
  Q_INVOKABLE static int usualListWidth() { return ListWidth().pixels; }
  bool showToolNames() const { return settings_.show_tool_names; }
  void setShowToolNames(bool value);

  bool designMode() const { return settings_.view_mode == ViewMode::kDesign; }
  void setDesignMode(bool value);
  bool showGroundGrid() const { return settings_.ground.show_grid; }
  void setShowGroundGrid(bool value);
  bool showAxes() const { return settings_.ground.show_axes; }
  void setShowAxes(bool value);
  bool showAxisLabels() const { return settings_.ground.show_labels; }
  void setShowAxisLabels(bool value);
  bool showOrigin() const { return settings_.ground.show_origin; }
  void setShowOrigin(bool value);
  bool showFrontGrid() const { return settings_.ground.show_front_grid; }
  void setShowFrontGrid(bool value);
  bool showSideGrid() const { return settings_.ground.show_side_grid; }
  void setShowSideGrid(bool value);
  double groundStep() const { return settings_.ground.step.mm; }
  void setGroundStep(double value);
  bool originInMiddle() const { return settings_.ground.origin == GroundOrigin::kMiddle; }
  void setOriginInMiddle(bool value);
  // For SolidTool, which has them as properties.
  void SetCutting(const CuttingSettings& value);
  bool snapsToObjects() const { return settings_.snaps_to_objects; }
  void setSnapsToObjects(bool value);
  void setHoleAllowance(double millimeters);
  bool snapsToGrid() const { return settings_.snaps_to_grid; }
  void setSnapsToGrid(bool value);
  bool showFaults() const { return settings_.show_faults; }
  bool showDimensions() const { return settings_.show_dimensions; }
  void setShowDimensions(bool value);
  void setShowFaults(bool value);
  int viewStyle() const { return static_cast<int>(settings_.view_style); }
  void setViewStyle(int value);
  bool smoothShading() const { return settings_.shading == Shading::kSmooth; }
  void setSmoothShading(bool value);
  bool orthographic() const { return settings_.projection == Projection::kOrthographic; }
  void setOrthographic(bool value);
  int undoMemoryMib() const { return settings_.undo_memory_mib; }
  void setUndoMemoryMib(int value);
  static int minimumUndoMemoryMib() { return kMinimumUndoMemory; }
  static int maximumUndoMemoryMib() { return kMaximumUndoMemory; }
  int repairMemoryMib() const { return settings_.repair.memory_limit.mib; }
  void setRepairMemoryMib(int value);
  static int minimumRepairMemoryMib() { return kMinimumRepairMemory; }
  static int maximumRepairMemoryMib();
  bool warnAboutRepairMemory() const { return settings_.repair.warn_about_memory; }
  void setWarnAboutRepairMemory(bool value);
  bool showRepairs() const { return settings_.repair.show_progress; }
  void setShowRepairs(bool value);
  double snapDistance() const { return settings_.snap_distance_mm.value; }
  void setSnapDistance(double value);
  double snapAngle() const { return settings_.snap_angle_degrees.value; }
  void setSnapAngle(double value);
  int orbitCenter() const { return static_cast<int>(settings_.controls.orbit_center); }
  void setOrbitCenter(int value);
  double orbitSpeed() const { return settings_.controls.orbit_speed; }
  void setOrbitSpeed(double value);
  double panSpeed() const { return settings_.controls.pan_speed; }
  void setPanSpeed(double value);
  double zoomSpeed() const { return settings_.controls.zoom_speed; }
  void setZoomSpeed(double value);
  bool reverseOrbitHorizontal() const { return settings_.controls.reverse_orbit_horizontal; }
  void setReverseOrbitHorizontal(bool value);
  bool reverseOrbitVertical() const { return settings_.controls.reverse_orbit_vertical; }
  void setReverseOrbitVertical(bool value);
  bool reversePan() const { return settings_.controls.reverse_pan; }
  void setReversePan(bool value);
  bool reverseZoom() const { return settings_.controls.reverse_zoom; }
  int scrollMeans() const { return static_cast<int>(settings_.controls.scroll_means); }
  void setScrollMeans(int means);
  void setReverseZoom(bool value);

  bool checkForUpdates() const { return settings_.updates.check == CheckForUpdates::kYes; }
  void setCheckForUpdates(bool value);
  bool saidWhetherToCheck() const { return settings_.updates.check != CheckForUpdates::kAsk; }
  bool offerPreviews() const { return settings_.updates.channel == UpdateChannel::kPreview; }
  void setOfferPreviews(bool value);
  bool downloadUpdates() const { return settings_.updates.download; }
  void setDownloadUpdates(bool value);

  QString path() const;
  QString pathReason() const;
  QString state() const;
  QStringList notes() const;
  QString problem() const;
  QString notice() const { return notice_; }

  // Uses what another window or program changed in the file.
  Q_INVOKABLE void checkFile();
  // Looks for the file again, such as after a drive was plugged in.
  Q_INVOKABLE void retry();
  // Goes on with the defaults and saves nothing.
  Q_INVOKABLE void useDefaults();
  Q_INVOKABLE void showFile() const;
  Q_INVOKABLE void copyPath() const;

 signals:
  void changed();
  void inputsChanged();
  void unitsChanged();
  void undoMemoryChanged();
  void stateChanged();

 private:
  explicit UserSettings(QObject* parent);

  // Changes a setting if `value` is different.
  template <typename Value>
  void Set(Value& setting, const Value& value);
  // Uses what was read from the file.
  void Use(const Profile& profile);
  // Makes these the settings in use, and tells everyone.
  void Adopt(const Settings& settings);
  void ShowAppearance();

  Settings settings_;
  Settings saved_;  // What the file has, as far as this knows.
  InputMap input_map_;
  ProfilePlaces places_;
  std::optional<ProfileLocation> location_;  // Nothing before Open().
  std::optional<FileStamp> stamp_;           // Of the file, when it was last read or written.
  bool saves_ = false;
  bool uses_own_palette_ = false;
  std::optional<Qt::ColorScheme> scheme_for_now_;
  std::vector<ProfileNote> notes_;
  QString notice_;
  QTimer save_timer_;
  QTimer file_timer_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_USER_SETTINGS_H_
