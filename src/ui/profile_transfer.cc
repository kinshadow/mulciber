#include "profile_transfer.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QStringList>
#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "controls.h"
#include "controls_model.h"
#include "user_settings.h"
#include "view_colors.h"

namespace mulciber {
namespace {

std::filesystem::path ToPath(const QUrl& file) {
  return {QFileInfo(file.toLocalFile()).absoluteFilePath().toStdU16String()};
}

QString NameOf(ProfileSection section) {
  switch (section) {
    case ProfileSection::kGeneral:
      return ProfileTransfer::tr("General: colors, lengths, undo and repairs");
    case ProfileSection::kRepairScripts:
      return ProfileTransfer::tr("Repair scripts: your own");
    case ProfileSection::kView:
      return ProfileTransfer::tr("What the view shows");
    case ProfileSection::kSnapping:
      return ProfileTransfer::tr("Steps for moving and turning");
    case ProfileSection::kPlates:
      return ProfileTransfer::tr("Plates and ground: sizes, looks and arranging");
    case ProfileSection::kMovement:
      return ProfileTransfer::tr("Moving the view");
    case ProfileSection::kInputs:
      return ProfileTransfer::tr("Controls: keys, clicks and gestures");
    case ProfileSection::kPlugins:
      return ProfileTransfer::tr("Plugins: which are on, and what they are used for");
    case ProfileSection::kSlicer:
      break;
  }
  return ProfileTransfer::tr("Program to open models in");
}

struct Word {
  std::string_view id;
  const char* text;
};

constexpr std::array kSettings = {
    Word{"general/appearance", QT_TRANSLATE_NOOP("Settings", "Light or dark")},
    Word{"general/units", QT_TRANSLATE_NOOP("Settings", "Lengths")},
    Word{"undo/memoryMiB", QT_TRANSLATE_NOOP("Settings", "Memory for undo, in MB")},
    Word{"repair/memoryLimitMiB",
         QT_TRANSLATE_NOOP("Settings", "Most memory for repairs, in MB, or 0 for any")},
    Word{"repair/warnAboutMemory",
         QT_TRANSLATE_NOOP("Settings", "Ask before a repair that needs more memory than is free")},
    Word{"repair/showProgress", QT_TRANSLATE_NOOP("Settings", "Show repairs on the model")},
    Word{"cutting/keepPainting", QT_TRANSLATE_NOOP("Settings", "Keep painting when cutting")},
    Word{"cutting/newSurfaces", QT_TRANSLATE_NOOP("Settings", "Color inside a cut")},
    Word{"cutting/filament", QT_TRANSLATE_NOOP("Settings", "Filament inside a cut")},
    Word{"view/showFaults", QT_TRANSLATE_NOOP("Settings", "Show faults")},
    Word{"view/showDimensions", QT_TRANSLATE_NOOP("Settings", "Show dimensions")},
    Word{"view/showCube", QT_TRANSLATE_NOOP("Settings", "Show the view cube")},
    Word{"view/showToolNames", QT_TRANSLATE_NOOP("Settings", "Show names in the toolbar")},
    Word{"view/showTooltips", QT_TRANSLATE_NOOP("Settings", "Show tooltips")},
    Word{"view/listWidth",
         QT_TRANSLATE_NOOP("Settings", "Width of the object list, or 0 for only pictures")},
    Word{"view/style", QT_TRANSLATE_NOOP("Settings", "View style")},
    Word{"view/shading", QT_TRANSLATE_NOOP("Settings", "Shading")},
    Word{"view/projection", QT_TRANSLATE_NOOP("Settings", "Projection")},
    Word{"view/overhangAngle", QT_TRANSLATE_NOOP("Settings", "Angle of overhangs, in degrees")},
    Word{"view/thinWall", QT_TRANSLATE_NOOP("Settings", "Thickness of thin walls, in mm")},
    Word{"colors/list", QT_TRANSLATE_NOOP("Settings", "Colors to choose from")},
    Word{"snapping/distance", QT_TRANSLATE_NOOP("Settings", "Step for moving, in mm")},
    Word{"snapping/angle", QT_TRANSLATE_NOOP("Settings", "Step for turning, in degrees")},
    Word{"view/mode", QT_TRANSLATE_NOOP("Settings", "Shown on")},
    Word{"snapping/toObjects", QT_TRANSLATE_NOOP("Settings", "Snap to other objects")},
    Word{"snapping/toGrid", QT_TRANSLATE_NOOP("Settings", "Snap to the lines of the grid")},
    Word{"screwHoles/allowance",
         QT_TRANSLATE_NOOP("Settings", "Added to the width of screw holes, in mm")},
    Word{"ground/showGrid", QT_TRANSLATE_NOOP("Settings", "Show the endless grid")},
    Word{"ground/showAxes", QT_TRANSLATE_NOOP("Settings", "Show the axes")},
    Word{"ground/showLabels", QT_TRANSLATE_NOOP("Settings", "Show distances on the axes")},
    Word{"ground/showOrigin", QT_TRANSLATE_NOOP("Settings", "Mark the origin")},
    Word{"ground/step",
         QT_TRANSLATE_NOOP("Settings", "Step of the endless grid, in mm (0: follows the zoom)")},
    Word{"ground/showFrontGrid", QT_TRANSLATE_NOOP("Settings", "Upright grid seen from the front")},
    Word{"ground/showSideGrid", QT_TRANSLATE_NOOP("Settings", "Upright grid seen from the side")},
    Word{"ground/origin", QT_TRANSLATE_NOOP("Settings", "Origin on the first plate")},
    Word{"plates/margin", QT_TRANSLATE_NOOP("Settings", "Margin at the edge of plates, in mm")},
    Word{"plates/gap", QT_TRANSLATE_NOOP("Settings", "Gap between objects, in mm")},
    Word{"plates/addPlates", QT_TRANSLATE_NOOP("Settings", "Add plates when arranging")},
    Word{"plates/showGrid", QT_TRANSLATE_NOOP("Settings", "Show the grid of plates")},
    Word{"plates/gridStep", QT_TRANSLATE_NOOP("Settings", "Step of the grid, in mm")},
    Word{"plates/showNames", QT_TRANSLATE_NOOP("Settings", "Show names and numbers of plates")},
    Word{"plates/showSize", QT_TRANSLATE_NOOP("Settings", "Show the size of plates")},
    Word{"plates/showHeight", QT_TRANSLATE_NOOP("Settings", "Show the height of plates")},
    Word{"plates/color", QT_TRANSLATE_NOOP("Settings", "Color of plates")},
    Word{"plate/default", QT_TRANSLATE_NOOP("Settings", "Plate of new documents")},
    Word{"controls/orbit/center", QT_TRANSLATE_NOOP("Settings", "Orbit around")},
    Word{"controls/orbit/speed", QT_TRANSLATE_NOOP("Settings", "Speed of orbiting")},
    Word{"controls/orbit/reverseHorizontal",
         QT_TRANSLATE_NOOP("Settings", "Reverse orbiting left and right")},
    Word{"controls/orbit/reverseVertical",
         QT_TRANSLATE_NOOP("Settings", "Reverse orbiting up and down")},
    Word{"controls/pan/speed", QT_TRANSLATE_NOOP("Settings", "Speed of panning")},
    Word{"controls/pan/reverse", QT_TRANSLATE_NOOP("Settings", "Reverse panning")},
    Word{"controls/zoom/speed", QT_TRANSLATE_NOOP("Settings", "Speed of zooming")},
    Word{"controls/zoom/reverse", QT_TRANSLATE_NOOP("Settings", "Reverse zooming")},
    Word{"controls/scrolling/means", QT_TRANSLATE_NOOP("Settings", "Scrolling means")},
    Word{"updates/check", QT_TRANSLATE_NOOP("Settings", "Look for updates")},
    Word{"updates/channel", QT_TRANSLATE_NOOP("Settings", "Versions")},
    Word{"updates/download", QT_TRANSLATE_NOOP("Settings", "Download updates by itself")},
    Word{"updates/skip", QT_TRANSLATE_NOOP("Settings", "Version to skip")},
    Word{"slicer/use", QT_TRANSLATE_NOOP("Settings", "Slicer")},
    Word{"slicer/name", QT_TRANSLATE_NOOP("Settings", "Name of the other program")},
};

// For the command lines of slicers.
constexpr std::array kSystems = {
    Word{"windows", QT_TRANSLATE_NOOP("Settings", "Windows")},
    Word{"macos", QT_TRANSLATE_NOOP("Settings", "macOS")},
    Word{"linux", QT_TRANSLATE_NOOP("Settings", "Linux")},
};

constexpr std::array kValues = {
    Word{"bambustudio", "Bambu Studio"},
    Word{"orcaslicer", "OrcaSlicer"},
    Word{"prusaslicer", "PrusaSlicer"},
    Word{"cura", "UltiMaker Cura"},
    Word{kOwnSlicer, QT_TRANSLATE_NOOP("Settings", "another program")},
    Word{"project", QT_TRANSLATE_NOOP("Settings", "the project")},
    Word{"3mf", QT_TRANSLATE_NOOP("Settings", "a plain 3MF")},
    Word{"stl", QT_TRANSLATE_NOOP("Settings", "an STL")},
    Word{"true", QT_TRANSLATE_NOOP("Settings", "yes")},
    Word{"false", QT_TRANSLATE_NOOP("Settings", "no")},
    Word{"system", QT_TRANSLATE_NOOP("Settings", "same as the system")},
    Word{"", QT_TRANSLATE_NOOP("Settings", "the usual one")},
    Word{"preview", QT_TRANSLATE_NOOP("Settings", "plates (print preview)")},
    Word{"design", QT_TRANSLATE_NOOP("Settings", "an endless ground (design)")},
    Word{"object", QT_TRANSLATE_NOOP("Settings", "that of the object")},
    Word{"cutter", QT_TRANSLATE_NOOP("Settings", "that of what cuts")},
    Word{"filament", QT_TRANSLATE_NOOP("Settings", "a filament")},
    Word{"corner", QT_TRANSLATE_NOOP("Settings", "the corner")},
    Word{"middle", QT_TRANSLATE_NOOP("Settings", "the middle")},
    Word{"round", QT_TRANSLATE_NOOP("Settings", "round")},
    Word{"blocked", QT_TRANSLATE_NOOP("Settings", "with areas that can't be used")},
    Word{"light", QT_TRANSLATE_NOOP("Settings", "light")},
    Word{"dark", QT_TRANSLATE_NOOP("Settings", "dark")},
    Word{"mm", QT_TRANSLATE_NOOP("Settings", "millimeters")},
    Word{"in", QT_TRANSLATE_NOOP("Settings", "inches")},
    Word{"shaded", QT_TRANSLATE_NOOP("Settings", "shaded")},
    Word{"edges", QT_TRANSLATE_NOOP("Settings", "with edges")},
    Word{"wireframe", QT_TRANSLATE_NOOP("Settings", "wireframe")},
    Word{"flat", QT_TRANSLATE_NOOP("Settings", "flat")},
    Word{"smooth", QT_TRANSLATE_NOOP("Settings", "smooth")},
    Word{"xray", QT_TRANSLATE_NOOP("Settings", "X-ray")},
    Word{"perspective", QT_TRANSLATE_NOOP("Settings", "perspective")},
    Word{"orthographic", QT_TRANSLATE_NOOP("Settings", "orthographic")},
    Word{"selection-then-pointer",
         QT_TRANSLATE_NOOP("Settings", "the selection, or else the pointer")},
    Word{"pointer", QT_TRANSLATE_NOOP("Settings", "the pointer")},
    Word{"view", QT_TRANSLATE_NOOP("Settings", "the middle of the view")},
    Word{"detect", QT_TRANSLATE_NOOP("Settings", "detected")},
    Word{"wheel", QT_TRANSLATE_NOOP("Settings", "mouse wheel")},
    Word{"ask", QT_TRANSLATE_NOOP("Settings", "ask")},
    Word{"no", QT_TRANSLATE_NOOP("Settings", "no")},
    Word{"yes", QT_TRANSLATE_NOOP("Settings", "yes")},
    Word{"stable", QT_TRANSLATE_NOOP("Settings", "finished versions only")},
    Word{"preview", QT_TRANSLATE_NOOP("Settings", "previews too")},
    Word{"trackpad", QT_TRANSLATE_NOOP("Settings", "trackpad")},
};

template <std::size_t kCount>
QString InWords(const std::array<Word, kCount>& words, const std::string& id) {
  const auto found = std::ranges::find(words, std::string_view(id), &Word::id);
  if (found != words.end()) {
    return QCoreApplication::translate("Settings", found->text);
  }
  // It may come from a stranger's file. Some characters would make it look like something else.
  QString text = QString::fromStdString(id);
  for (QChar& c : text) {
    if (!c.isPrint() || c.category() == QChar::Other_Format) {
      c = QChar::ReplacementCharacter;
    }
  }
  return text;
}

// Such as "plugin/io.github.example.foo" or "open/ply".
QString NameOfPluginSetting(const std::string& id) {
  const std::size_t slash = id.find('/') + 1;
  const std::string kind = id.substr(0, slash);
  const QString rest = InWords(std::array<Word, 0>{}, id.substr(slash));
  if (kind == "open/") {
    return ProfileTransfer::tr("Plugin that opens .%1").arg(rest);
  }
  return kind == "export/" ? ProfileTransfer::tr("Plugin that exports .%1").arg(rest)
                           : ProfileTransfer::tr("Use “%1”").arg(rest);
}

// Such as "colors/dark/selection". Nothing if it is something else.
QString NameOfViewColor(const std::string& id) {
  for (std::size_t i = 0; i < kViewColorCount; ++i) {
    const std::string end = std::string("/") + kViewColorIds.at(i);
    const QString name = ViewColors::NameOf(static_cast<ViewColor>(i));
    if (id == "colors/light" + end) {
      return ProfileTransfer::tr("Color in light mode, %1").arg(name);
    }
    if (id == "colors/dark" + end) {
      return ProfileTransfer::tr("Color in dark mode, %1").arg(name);
    }
  }
  return {};
}

// Such as "slicer/windows/cura". Nothing if it is something else.
QString NameOfSlicer(const std::string& id) {
  constexpr std::string_view kStart = "slicer/";
  const std::size_t slash = id.find('/', kStart.size());
  if (!id.starts_with(kStart) || slash == std::string::npos) {
    return {};
  }
  return ProfileTransfer::tr("Starting %1 on %2")
      .arg(InWords(kValues, id.substr(slash + 1)),
           InWords(kSystems, id.substr(kStart.size(), slash - kStart.size())));
}

QString NameOfSetting(const std::string& id) {
  if (const QString slicer = NameOfSlicer(id); !slicer.isEmpty()) {
    return slicer;
  }
  const QString color = NameOfViewColor(id);
  return color.isEmpty() ? InWords(kSettings, id) : color;
}

QString InWords(const SettingChange& change) {
  if (change.section == ProfileSection::kPlugins) {
    const auto value = [&change](const std::vector<std::string>& texts) {
      if (!texts.empty()) {
        return InWords(kValues, texts.front());
      }
      return change.id.starts_with("plugin/") ? InWords(kValues, "true")
                                              : ProfileTransfer::tr("the first that fits");
    };
    return ProfileTransfer::tr("%1: %2 → %3")
        .arg(NameOfPluginSetting(change.id), value(change.before), value(change.after));
  }
  const auto values = [&change](const std::vector<std::string>& texts) {
    QStringList result;
    for (const std::string& text : texts) {
      result.append(change.section == ProfileSection::kInputs ? Controls::Describe(text)
                                                              : InWords(kValues, text));
    }
    if (result.empty()) {
      return change.section == ProfileSection::kSlicer ? ProfileTransfer::tr("the usual one")
                                                       : ProfileTransfer::tr("nothing");
    }
    return result.join(", ");
  };
  constexpr std::string_view kOwnPlate = "plate/own/";
  constexpr std::string_view kScript = "script/";
  const QString name = change.section == ProfileSection::kInputs ? NameOfAction(change.id)
                       : change.id.starts_with(kOwnPlate)
                           ? ProfileTransfer::tr("Plate “%1”")
                                 .arg(InWords(kSettings, change.id.substr(kOwnPlate.size())))
                       : change.id.starts_with(kScript)
                           ? ProfileTransfer::tr("Script “%1”")
                                 .arg(InWords(kSettings, change.id.substr(kScript.size())))
                           : NameOfSetting(change.id);
  return ProfileTransfer::tr("%1: %2 → %3").arg(name, values(change.before), values(change.after));
}

const Settings& Current() { return UserSettings::Instance().settings(); }

}  // namespace

ProfileTransfer::ProfileTransfer(QObject* parent) : QObject(parent) {
  // The file of the settings may change while the user looks at this.
  connect(&UserSettings::Instance(), &UserSettings::changed, this, [this] {
    if (mode_ != Nothing) {
      emit sectionsChanged();
    }
  });
  connect(this, &ProfileTransfer::sectionsChanged, this, &ProfileTransfer::chosenChanged);
}

bool ProfileTransfer::isProfile(const QUrl& file) {
  return file.isLocalFile() &&
         QFileInfo(file.toLocalFile()).suffix().compare("xml", Qt::CaseInsensitive) == 0;
}

void ProfileTransfer::Start(Mode mode, const ProfileSections& available,
                            const ProfileSections& chosen) {
  mode_ = mode;
  available_ = available;
  chosen_ = chosen;
  emit sectionsChanged();
}

void ProfileTransfer::startExport() {
  imported_.reset();
  Start(Exporting, AllProfileSections(), AllProfileSections());
}

void ProfileTransfer::startControlsExport() {
  imported_.reset();
  Start(Exporting, {ProfileSection::kInputs}, {ProfileSection::kInputs});
}

void ProfileTransfer::startReset() {
  imported_.reset();
  Start(Resetting, AllProfileSections(), {});
}

bool ProfileTransfer::startImport(const QUrl& file) {
  return StartImport(file, AllProfileSections());
}

bool ProfileTransfer::startControlsImport(const QUrl& file) {
  return StartImport(file, {ProfileSection::kInputs});
}

bool ProfileTransfer::StartImport(const QUrl& file, const ProfileSections& wanted) {
  const std::filesystem::path path = ToPath(file);
  file_name_ = QFileInfo(file.toLocalFile()).fileName();
  if (!file.isLocalFile()) {
    emit failed(tr("Settings can only be imported from this computer."));
    return false;
  }
  std::variant<ImportedProfile, ProfileError> read = ReadProfileToImport(path);
  if (const auto* const error = std::get_if<ProfileError>(&read)) {
    emit failed(
        *error == ProfileError::kNotAProfile
            ? tr("“%1” doesn't have settings of Mulciber, or it is damaged.").arg(file_name_)
            : tr("“%1” can't be read. Check that you may open it.").arg(file_name_));
    return false;
  }
  imported_ = std::get<ImportedProfile>(std::move(read));
  std::erase_if(imported_->sections,
                [&wanted](ProfileSection section) { return !wanted.contains(section); });
  if (imported_->sections.empty()) {
    imported_.reset();
    emit failed((wanted == AllProfileSections() ? tr("There are no settings in “%1”.")
                                                : tr("There are no controls in “%1”."))
                    .arg(file_name_));
    return false;
  }
  resets_others_ = true;
  // The command line of a program needs its own yes (CF13, IO11).
  ProfileSections chosen = imported_->sections;
  chosen.erase(ProfileSection::kSlicer);
  Start(Importing, imported_->sections, chosen);
  return true;
}

void ProfileTransfer::setResetsOthers(bool value) {
  if (value != resets_others_) {
    resets_others_ = value;
    emit sectionsChanged();
  }
}

Settings ProfileTransfer::Target() const {
  return mode_ == Importing && imported_ ? ImportInto(Current(), *imported_, resets_others_)
                                         : Settings{};
}

QVariantList ProfileTransfer::sections() const {
  const Settings target = Target();
  QVariantList result;
  for (const ProfileSection section : available_) {
    QStringList changes;
    QString warning;
    if (mode_ != Exporting) {
      for (const SettingChange& change :
           Differences(Current(), WithSections(Current(), target, {section}))) {
        changes.append(InWords(change));
        if (section == ProfileSection::kSlicer && !change.after.empty()) {
          warning =
              tr("“Open in…” would start this program. Accept it only if you know it and trust "
                 "where the file comes from.");
        }
      }
    }
    result.append(QVariantMap{{"id", static_cast<int>(section)},
                              {"name", NameOf(section)},
                              {"isChosen", chosen_.contains(section)},
                              {"changes", changes},
                              {"warning", warning}});
  }
  return result;
}

bool ProfileTransfer::canFinish() const {
  if (mode_ == Exporting) {
    return !chosen_.empty();
  }
  return mode_ != Nothing && WithSections(Current(), Target(), chosen_) != Current();
}

void ProfileTransfer::choose(int section, bool is_chosen) {
  const auto value = static_cast<ProfileSection>(section);
  if (!available_.contains(value)) {
    return;
  }
  if (is_chosen) {
    chosen_.insert(value);
  } else {
    chosen_.erase(value);
  }
  emit chosenChanged();
}

void ProfileTransfer::exportTo(const QUrl& file) const {
  const QString name = QFileInfo(file.toLocalFile()).fileName();
  const std::filesystem::path path = ToPath(file);
  std::error_code error;
  if (std::filesystem::equivalent(
          path, std::filesystem::path(UserSettings::Instance().path().toStdU16String()), error)) {
    emit failed(tr("“%1” is the settings file in use. Choose another name.").arg(name));
  } else if (!file.isLocalFile() || !ExportProfile(path, Current(), chosen_)) {
    emit failed(tr("“%1” can't be written. Check that the disk has space and that you may change "
                   "the file.")
                    .arg(name));
  }
}

void ProfileTransfer::finish() {
  if (mode_ == Importing || mode_ == Resetting) {
    const Settings result = WithSections(Current(), Target(), chosen_);
    mode_ = Nothing;
    UserSettings::Instance().SetAll(result);
  }
}

}  // namespace mulciber
