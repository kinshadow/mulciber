#include "user_settings.h"

#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QJSEngine>
#include <QLocale>
#include <QPalette>
#include <QStandardPaths>
#include <QStyleHints>
#include <QUrl>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <utility>
#include <variant>

#include "platform/process.h"

namespace mulciber {
namespace {

QString ToQString(const std::filesystem::path& path) {
  return QDir::toNativeSeparators(QString::fromStdU16String(path.generic_u16string()));
}

std::filesystem::path ToPath(const QString& text) { return {text.toStdU16String()}; }

QPalette PaletteFor(Qt::ColorScheme scheme) {
  const bool dark = scheme == Qt::ColorScheme::Dark;
  const QColor text = dark ? QColor(0xf0, 0xf0, 0xf0) : QColor(Qt::black);
  const QColor button = dark ? QColor(0x4a, 0x4a, 0x4a) : QColor(0xef, 0xef, 0xef);
  // Works out the shades of the edges from these.
  QPalette palette(button, dark ? QColor(0x38, 0x38, 0x38) : QColor(0xef, 0xef, 0xef));
  palette.setColor(QPalette::WindowText, text);
  palette.setColor(QPalette::Text, text);
  palette.setColor(QPalette::ButtonText, text);
  palette.setColor(QPalette::Base, dark ? QColor(0x18, 0x18, 0x18) : QColor(Qt::white));
  palette.setColor(QPalette::ToolTipBase, palette.color(QPalette::Base));
  palette.setColor(QPalette::ToolTipText, text);
  palette.setColor(QPalette::Highlight, QColor(0x30, 0x8c, 0xc6));
  palette.setColor(QPalette::HighlightedText, Qt::white);
  QColor faint = text;
  faint.setAlpha(0x70);
  palette.setColor(QPalette::PlaceholderText, faint);
  for (const QPalette::ColorRole role :
       {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
    palette.setColor(QPalette::Disabled, role, faint);
  }
  return palette;
}

}  // namespace

UserSettings::UserSettings(QObject* parent) : QObject(parent) {
  constexpr std::chrono::milliseconds kPause{500};
  save_timer_.setInterval(kPause);
  save_timer_.setSingleShot(true);
  connect(&save_timer_, &QTimer::timeout, this, &UserSettings::Flush);
  connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &UserSettings::Flush);

  constexpr std::chrono::seconds kFileInterval{2};
  file_timer_.setInterval(kFileInterval);
  connect(&file_timer_, &QTimer::timeout, this, &UserSettings::checkFile);
  if (const auto* const app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
    const auto follow = [this](Qt::ApplicationState state) {
      if (state == Qt::ApplicationActive) {
        checkFile();
        file_timer_.start();
      } else {
        file_timer_.stop();
      }
    };
    connect(app, &QGuiApplication::applicationStateChanged, this, follow);
    follow(QGuiApplication::applicationState());
  }
}

UserSettings& UserSettings::Instance() {
  static auto* const instance = new UserSettings(QCoreApplication::instance());
  return *instance;
}

UserSettings* UserSettings::create(QQmlEngine* /*engine*/, QJSEngine* /*script_engine*/) {
  UserSettings* const instance = &Instance();
  QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
  return instance;
}

void UserSettings::OpenAtStart(const std::optional<QString>& command_line) {
  constexpr const char* kVariable = "MULCIBER_PROFILE";
  ProfilePlaces places;
  if (command_line) {
    places.command_line = ToPath(*command_line);
  }
  if (qEnvironmentVariableIsSet(kVariable)) {
    places.environment = ToPath(qEnvironmentVariable(kVariable));
  }
  places.standard_folder =
      ToPath(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
  Open(std::move(places));
}

void UserSettings::Open(ProfilePlaces places) {
  places_ = std::move(places);
  retry();
}

void UserSettings::retry() {
  location_ = FindProfile(places_);
  saves_ = false;
  notice_.clear();
  notes_.clear();
  if (!location_->error) {
    const std::variant<Profile, ProfileError> opened = OpenProfile(location_->path);
    if (const auto* error = std::get_if<ProfileError>(&opened)) {
      location_->error = *error;
    } else {
      const auto& profile = std::get<Profile>(opened);
      saves_ = !profile.is_read_only;
      stamp_ = FileStamp::Of(location_->path);
      Use(profile);
      if (profile.is_read_only && !profile.was_damaged) {
        notice_ =
            tr("Your settings file can't be written, so changes to settings last until "
               "Mulciber closes.");
      } else if (!profile.notes.empty() && !profile.was_damaged) {
        notice_ =
            tr("Some of your settings weren't understood, so their defaults are used. "
               "See Settings, Profile.");
      }
    }
  }
  emit stateChanged();
}

void UserSettings::useDefaults() {
  location_.reset();
  emit stateChanged();
}

void UserSettings::Use(const Profile& profile) {
  saved_ = profile.settings;
  notes_ = profile.notes;
  if (profile.was_damaged) {
    notice_ = profile.damaged_file
                  ? tr("Your settings file was damaged. Mulciber went back to an earlier copy, or "
                       "to the defaults if there was none, and kept the damaged file as “%1”.")
                        .arg(ToQString(*profile.damaged_file))
                  : tr("Your settings file is damaged and can't be replaced, so changes to "
                       "settings last until Mulciber closes.");
  }
  Adopt(profile.settings);
}

void UserSettings::Adopt(const Settings& settings) {
  const bool inputs_differ = settings.controls.inputs != settings_.controls.inputs;
  const bool undo_differs = settings.undo_memory_mib != settings_.undo_memory_mib;
  const bool units_differ = settings.units != settings_.units;
  settings_ = settings;
  if (inputs_differ) {
    input_map_ = InputMap(settings_.controls.inputs);
    emit inputsChanged();
  }
  if (undo_differs) {
    emit undoMemoryChanged();
  }
  if (units_differ) {
    emit unitsChanged();
  }
  ShowAppearance();
  emit changed();
}

void UserSettings::SetAll(const Settings& settings) {
  if (settings != settings_) {
    save_timer_.start();
    Adopt(settings);
  }
}

void UserSettings::checkFile() {
  if (!location_ || location_->error) {
    return;
  }
  const std::optional<FileStamp> stamp = FileStamp::Of(location_->path);
  // If the file is gone, the next change writes it again.
  if (!stamp || stamp == stamp_) {
    return;
  }
  const std::variant<Profile, ProfileError> read = ReadProfile(location_->path);
  const auto* const profile = std::get_if<Profile>(&read);
  if (profile == nullptr) {
    // Another program may be writing it just now, so look again.
    return;
  }
  stamp_ = stamp;
  const Settings merged = Merge(saved_, settings_, profile->settings);
  saved_ = profile->settings;
  notes_ = profile->notes;
  if (merged != settings_) {
    Adopt(merged);
  }
  emit stateChanged();
}

void UserSettings::Flush() {
  save_timer_.stop();
  if (!saves_ || !location_ || settings_ == saved_) {
    return;
  }
  const std::variant<Profile, ProfileError> result =
      SaveProfile(location_->path, saved_, settings_);
  if (const auto* profile = std::get_if<Profile>(&result)) {
    stamp_ = FileStamp::Of(location_->path);
    Use(*profile);
  } else {
    // Tried again after the next change.
    notice_ = tr("Your settings can't be saved to “%1”. Check that the disk has space and that you "
                 "may change the file.")
                  .arg(path());
  }
  emit stateChanged();
}

template <typename Value>
void UserSettings::Set(Value& setting, const Value& value) {
  if (setting != value) {
    setting = value;
    save_timer_.start();
    emit changed();
  }
}

void UserSettings::setUndoMemoryMib(int value) {
  value = std::clamp(value, kMinimumUndoMemory, kMaximumUndoMemory);
  if (value != settings_.undo_memory_mib) {
    Set(settings_.undo_memory_mib, value);
    emit undoMemoryChanged();
  }
}

int UserSettings::maximumRepairMemoryMib() {
  const auto mib =
      static_cast<int>(std::min<std::uint64_t>(PhysicalMemory() >> 20U, kMaximumRepairMemory));
  return mib > 0 ? std::max(mib, kMinimumRepairMemory) : kMaximumRepairMemory;
}

void UserSettings::setRepairMemoryMib(int value) {
  Set(settings_.repair.memory_limit,
      RepairMemory{value <= 0 ? 0 : std::clamp(value, kMinimumRepairMemory, kMaximumRepairMemory)});
}

void UserSettings::setWarnAboutRepairMemory(bool value) {
  Set(settings_.repair.warn_about_memory, value);
}

void UserSettings::setShowRepairs(bool value) { Set(settings_.repair.show_progress, value); }

void UserSettings::SetInputs(const CustomInputs& inputs) {
  if (inputs != settings_.controls.inputs) {
    input_map_ = InputMap(inputs);
    Set(settings_.controls.inputs, inputs);
    emit inputsChanged();
  }
}

void UserSettings::SetSlicer(const SlicerSettings& slicer) { Set(settings_.slicer, slicer); }

void UserSettings::SetPlugins(const PluginSettings& plugins) { Set(settings_.plugins, plugins); }

void UserSettings::SetPlates(const PlateSettings& plates) { Set(settings_.plates, plates); }

void UserSettings::SetRepairScripts(
    const std::map<std::string, RepairScript, std::less<>>& scripts) {
  Set(settings_.repair.scripts, scripts);
}

void UserSettings::SetViewColors(const ViewColorSettings& colors) {
  Set(settings_.view_colors, colors);
}

void UserSettings::SetColors(const ColorList& colors) { Set(settings_.colors, colors); }

void UserSettings::setUnits(int value) {
  const auto units = static_cast<LengthUnit>(std::clamp(value, 0, 1));
  if (units != settings_.units) {
    Set(settings_.units, units);
    emit unitsChanged();
  }
}

QString UserSettings::unitName() const {
  return settings_.units == LengthUnit::kInches ? tr("in") : tr("mm");
}

QString UserSettings::FormatNumber(double value, int decimals) {
  const double scale = std::pow(10, decimals);
  return QLocale().toString(std::round(value * scale) / scale + 0.0, 'f', decimals);
}

QString UserSettings::LengthNumber(double millimeters) const {
  return FormatNumber(millimeters / unitMillimeters(), unitDecimals());
}

QString UserSettings::LengthText(double millimeters) const {
  return tr("%1 %2").arg(LengthNumber(millimeters), unitName());
}

QString UserSettings::AreaText(double square_mm) const {
  if (settings_.units == LengthUnit::kInches) {
    return tr("%1 in²").arg(FormatNumber(square_mm / (25.4 * 25.4), 3));
  }
  return square_mm < 1000 ? tr("%1 mm²").arg(FormatNumber(square_mm, 2))
                          : tr("%1 cm²").arg(FormatNumber(square_mm / 100, 2));
}

QString UserSettings::SmallLengthText(double millimeters) const {
  return tr("%1 %2").arg(FormatNumber(millimeters / unitMillimeters(), unitDecimals() + 1),
                         unitName());
}

QString UserSettings::VolumeText(double cubic_mm) const {
  if (settings().units == LengthUnit::kInches) {
    constexpr double kInch = 25.4;
    return tr("%1 in³").arg(FormatNumber(cubic_mm / (kInch * kInch * kInch), 3));
  }
  return cubic_mm < 1000 ? tr("%1 mm³").arg(FormatNumber(cubic_mm, 2))
                         : tr("%1 cm³").arg(FormatNumber(cubic_mm / 1000, 2));
}

void UserSettings::setSnapDistance(double value) {
  Set(settings_.snap_distance_mm, SnapStep{std::clamp(value, 0.0, kMaximumSnapStep)});
}

void UserSettings::setSnapAngle(double value) {
  Set(settings_.snap_angle_degrees, SnapStep{std::clamp(value, 0.0, kMaximumSnapStep)});
}

void UserSettings::setAppearance(int value) {
  if (scheme_for_now_ || value != appearance()) {
    if (value < 0 || value > static_cast<int>(Appearance::kDark)) {
      return;
    }
    scheme_for_now_.reset();
    settings_.appearance = static_cast<Appearance>(value);
    ShowAppearance();
    save_timer_.start();
    emit changed();
  }
}

void UserSettings::setDesignMode(bool value) {
  Set(settings_.view_mode, value ? ViewMode::kDesign : ViewMode::kPreview);
}

void UserSettings::setShowGroundGrid(bool value) { Set(settings_.ground.show_grid, value); }

void UserSettings::setShowAxes(bool value) { Set(settings_.ground.show_axes, value); }

void UserSettings::setShowAxisLabels(bool value) { Set(settings_.ground.show_labels, value); }

void UserSettings::setShowOrigin(bool value) { Set(settings_.ground.show_origin, value); }

void UserSettings::setShowFrontGrid(bool value) { Set(settings_.ground.show_front_grid, value); }

void UserSettings::setShowSideGrid(bool value) { Set(settings_.ground.show_side_grid, value); }

void UserSettings::setGroundStep(double value) {
  Set(settings_.ground.step,
      GroundStep{value > 0 ? std::clamp(value, kMinimumGroundStep, kMaximumGroundStep) : 0});
}

void UserSettings::setOriginInMiddle(bool value) {
  Set(settings_.ground.origin, value ? GroundOrigin::kMiddle : GroundOrigin::kCorner);
}

void UserSettings::setHoleAllowance(double millimeters) {
  Set(settings_.hole_allowance, HoleAllowance{std::clamp(millimeters, 0.0, kMaximumHoleAllowance)});
}
void UserSettings::setSnapsToObjects(bool value) { Set(settings_.snaps_to_objects, value); }
void UserSettings::setSnapsToGrid(bool value) { Set(settings_.snaps_to_grid, value); }

void UserSettings::SetCutting(const CuttingSettings& value) { Set(settings_.cutting, value); }

void UserSettings::setOverhangAngle(double degrees) {
  Set(settings_.overhang_angle,
      OverhangAngle{std::clamp(degrees, kMinimumOverhangAngle, kMaximumOverhangAngle)});
}

void UserSettings::setThinWall(double millimeters) {
  Set(settings_.thin_wall, ThinWall{std::clamp(millimeters, kMinimumThinWall, kMaximumThinWall)});
}

void UserSettings::setListWidth(int value) {
  Set(settings_.list_width, ListWidth{fittingListWidth(value)});
}

int UserSettings::fittingListWidth(double wanted) {
  // Names that are cut off after a few letters say less than pictures.
  constexpr double kOnlyPicturesBelow = 150;
  if (!(wanted >= kOnlyPicturesBelow)) {
    return 0;
  }
  return static_cast<int>(
      std::lround(std::clamp(wanted, double{kMinimumListWidth}, double{kMaximumListWidth})));
}

int UserSettings::nextListWidth(int width, bool wider) {
  constexpr int kStep = 20;
  if (wider) {
    return std::clamp(width + kStep, kMinimumListWidth, kMaximumListWidth);
  }
  return width <= kMinimumListWidth ? 0 : std::max(width - kStep, kMinimumListWidth);
}

void UserSettings::setShowTooltips(bool value) { Set(settings_.show_tooltips, value); }

void UserSettings::setShowToolNames(bool value) { Set(settings_.show_tool_names, value); }
void UserSettings::setShowCube(bool value) { Set(settings_.show_cube, value); }

void UserSettings::setCheckForUpdates(bool value) {
  Set(settings_.updates.check, value ? CheckForUpdates::kYes : CheckForUpdates::kNo);
}

void UserSettings::setOfferPreviews(bool value) {
  Set(settings_.updates.channel, value ? UpdateChannel::kPreview : UpdateChannel::kStable);
}

void UserSettings::setDownloadUpdates(bool value) { Set(settings_.updates.download, value); }

void UserSettings::SetSkippedVersion(const std::string& version) {
  Set(settings_.updates.skipped_version, version);
}

void UserSettings::setShowFaults(bool value) { Set(settings_.show_faults, value); }

void UserSettings::setShowDimensions(bool value) { Set(settings_.show_dimensions, value); }

void UserSettings::setViewStyle(int value) {
  if (value >= 0 && value <= static_cast<int>(ViewStyle::kXray)) {
    Set(settings_.view_style, static_cast<ViewStyle>(value));
  }
}

void UserSettings::setSmoothShading(bool value) {
  Set(settings_.shading, value ? Shading::kSmooth : Shading::kFlat);
}

void UserSettings::setOrthographic(bool value) {
  Set(settings_.projection, value ? Projection::kOrthographic : Projection::kPerspective);
}

void UserSettings::setOrbitCenter(int value) {
  if (value >= 0 && value <= static_cast<int>(OrbitCenter::kView)) {
    Set(settings_.controls.orbit_center, static_cast<OrbitCenter>(value));
  }
}

void UserSettings::setOrbitSpeed(double value) {
  Set(settings_.controls.orbit_speed, std::clamp(value, kMinimumSpeed, kMaximumSpeed));
}

void UserSettings::setPanSpeed(double value) {
  Set(settings_.controls.pan_speed, std::clamp(value, kMinimumSpeed, kMaximumSpeed));
}

void UserSettings::setZoomSpeed(double value) {
  Set(settings_.controls.zoom_speed, std::clamp(value, kMinimumSpeed, kMaximumSpeed));
}

void UserSettings::setReverseOrbitHorizontal(bool value) {
  Set(settings_.controls.reverse_orbit_horizontal, value);
}

void UserSettings::setReverseOrbitVertical(bool value) {
  Set(settings_.controls.reverse_orbit_vertical, value);
}

void UserSettings::setReversePan(bool value) { Set(settings_.controls.reverse_pan, value); }

void UserSettings::setScrollMeans(int means) {
  Set(settings_.controls.scroll_means, static_cast<ScrollMeans>(std::clamp(means, 0, 2)));
}

void UserSettings::setReverseZoom(bool value) { Set(settings_.controls.reverse_zoom, value); }

void UserSettings::showForNow(bool dark) {
  scheme_for_now_ = dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light;
  ShowAppearance();
  emit changed();
}

void UserSettings::ShowAppearance() {
  Qt::ColorScheme scheme = Qt::ColorScheme::Unknown;  // Follows the system.
  if (scheme_for_now_) {
    scheme = *scheme_for_now_;
  } else if (settings_.appearance == Appearance::kLight) {
    scheme = Qt::ColorScheme::Light;
  } else if (settings_.appearance == Appearance::kDark) {
    scheme = Qt::ColorScheme::Dark;
  }
  QStyleHints* const hints = QGuiApplication::styleHints();
  hints->setColorScheme(scheme);
  // Some Linux desktops can't do it. An empty palette is the system's own.
  uses_own_palette_ = scheme != Qt::ColorScheme::Unknown && hints->colorScheme() != scheme;
  QGuiApplication::setPalette(uses_own_palette_ ? PaletteFor(scheme) : QPalette());
}

QString UserSettings::path() const { return location_ ? ToQString(location_->path) : QString(); }

QString UserSettings::pathReason() const {
  if (!location_) {
    return {};
  }
  switch (location_->source) {
    case ProfileSource::kCommandLine:
      return tr("Chosen with --profile on the command line");
    case ProfileSource::kEnvironment:
      return tr("Chosen with the environment variable MULCIBER_PROFILE");
    case ProfileSource::kStandard:
      break;
  }
  return tr("The usual place on this system");
}

QString UserSettings::state() const {
  if (!location_ || location_->error) {
    return tr("No settings file is in use. Changes last until Mulciber closes.");
  }
  return saves_ ? tr("Changes are saved to this file.")
                : tr("This file can't be written. Changes last until Mulciber closes.");
}

QStringList UserSettings::notes() const {
  QStringList result;
  for (const ProfileNote& note : notes_) {
    result.append(QString::fromStdString(note.place + ": " + note.value));
  }
  return result;
}

QString UserSettings::problem() const {
  if (!location_ || !location_->error) {
    return {};
  }
  QString what;
  switch (*location_->error) {
    case ProfileError::kRelativePath:
      what =
          tr("It must be a full path, since a relative one depends on where Mulciber is started.");
      break;
    case ProfileError::kNotReachable:
      what = tr("The folder can't be found. Is it on a drive that isn't connected?");
      break;
    case ProfileError::kCannotRead:
      what = tr("The file can't be read. Check that you may open it.");
      break;
    case ProfileError::kCannotWrite:
      what =
          tr("There is no file yet, and it can't be made. Check that you may write to the "
             "folder.");
      break;
    case ProfileError::kNotAProfile:  // Opening it goes on with an earlier copy instead.
      break;
  }
  return tr("“%1” can't be used for your settings. %2\n\n%3.").arg(path(), what, pathReason());
}

void UserSettings::showFile() const {
  if (location_) {
    QDesktopServices::openUrl(QUrl::fromLocalFile(
        QString::fromStdU16String(location_->path.parent_path().generic_u16string())));
  }
}

void UserSettings::copyPath() const { QGuiApplication::clipboard()->setText(path()); }

}  // namespace mulciber
