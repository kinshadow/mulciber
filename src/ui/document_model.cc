#include "document_model.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFuture>
#include <QGuiApplication>
#include <QLocale>
#include <QLoggingCategory>
#include <QPromise>
#include <QThreadPool>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/document/organize.h"
#include "core/document/part_edit.h"
#include "core/document/plates.h"
#include "core/document/push.h"
#include "core/document/work_plane.h"
#include "core/geometry/primitives.h"
#include "core/io/project_changes.h"
#include "core/io/project_updater.h"
#include "text_outlines.h"
#include "user_settings.h"

namespace mulciber {
namespace {

// What it writes is for a report of a problem, so it names no files.
Q_LOGGING_CATEGORY(lcDocument, "mulciber.document")

struct RecoveryPlace {
  std::filesystem::path folder;  // Empty if there are no recovery copies.
  std::chrono::milliseconds delay{0};
};

RecoveryPlace& SharedRecovery() {
  static RecoveryPlace place;
  return place;
}

// One after the other, since a file that is being read for a recovery copy can't be replaced on
// Windows. The app waits for it when it quits.
QThreadPool& SavingThread() {
  static QThreadPool* const pool = [] {
    auto* const result = new QThreadPool(QCoreApplication::instance());
    result->setMaxThreadCount(1);
    return result;
  }();
  return *pool;
}

QString ToQString(const std::optional<std::string_view>& text) {
  return text ? QString::fromUtf8(text->data(), static_cast<qsizetype>(text->size())) : QString();
}

// The start of its first line that isn't empty.
std::string NameOf(const TextShape& text) {
  constexpr qsizetype kLongest = 30;
  const QString words = QString::fromStdString(text.text).trimmed().section(u'\n', 0, 0).trimmed();
  return (words.size() > kLongest ? words.left(kLongest) + u'…' : words).toStdString();
}

QString NameOf(PrimitiveShape shape) {
  switch (shape) {
    case PrimitiveShape::kBox:
      return DocumentModel::tr("Box");
    case PrimitiveShape::kCylinder:
      return DocumentModel::tr("Cylinder");
    case PrimitiveShape::kCone:
      return DocumentModel::tr("Cone");
    case PrimitiveShape::kPyramid:
      return DocumentModel::tr("Pyramid");
    case PrimitiveShape::kSphere:
      return DocumentModel::tr("Sphere");
    case PrimitiveShape::kWedge:
      return DocumentModel::tr("Wedge");
    case PrimitiveShape::kPrism:
      return DocumentModel::tr("Hexagonal Prism");
    case PrimitiveShape::kTetrahedron:
      return DocumentModel::tr("Tetrahedron");
    case PrimitiveShape::kTorus:
      return DocumentModel::tr("Torus");
    case PrimitiveShape::kTube:
      return DocumentModel::tr("Tube");
  }
  return {};
}

// Says what happened, to which file, and what to do next (RO3).
QString Describe(const LoadError& error, const QString& name) {
  using Kind = LoadError::Kind;
  const QString detail = QString::fromStdString(error.detail);
  switch (error.kind) {
    case Kind::kCannotOpen:
      return DocumentModel::tr(
                 "“%1” can't be read. Check that it still exists and that you may "
                 "open it.")
          .arg(name);
    case Kind::kNotAPackage:
      return DocumentModel::tr(
                 "“%1” is not a 3MF file, or is damaged. Try to get or save it again.")
          .arg(name);
    case Kind::kNoModel:
      return DocumentModel::tr("“%1” holds no 3D model.").arg(name);
    case Kind::kNothingToShow:
      return DocumentModel::tr("“%1” holds no objects.").arg(name);
    case Kind::kOnlySliced:
      return DocumentModel::tr(
                 "“%1” holds a print that is already sliced, and no model that could be shown or "
                 "changed. Open the project that it was made from.")
          .arg(name);
    case Kind::kUnsupportedExtension:
      return DocumentModel::tr("“%1” needs a 3MF extension that Mulciber doesn't support: %2")
          .arg(name, detail);
    case Kind::kEncrypted:
      return DocumentModel::tr("“%1” is encrypted, so it can't be opened.").arg(name);
    case Kind::kTooLarge:
      return DocumentModel::tr("“%1” is too large to open.").arg(name);
    case Kind::kOutOfMemory:
      return DocumentModel::tr(
                 "There isn't enough memory to open “%1”. Close other programs and "
                 "try again.")
          .arg(name);
    case Kind::kUnknownFormat:
      return DocumentModel::tr("Mulciber doesn't know the format of “%1”.").arg(name);
    case Kind::kImportFailed:
      return DocumentModel::tr("“%1” can't be read. %2").arg(name, detail).trimmed();
    case Kind::kPluginCrashed:
      return DocumentModel::
          tr("The plugin “%2” stopped while reading “%1”. The file may be damaged. Nothing that "
             "is open here was harmed.")
              .arg(name, detail);
    case Kind::kBadPlugin:
      return DocumentModel::tr("The plugin “%2”, which reads “%1”, can't be started.")
          .arg(name, detail);
    case Kind::kNoWorker:
      return DocumentModel::
          tr("“%1” can't be read, because a part of Mulciber is missing. Install Mulciber again.")
              .arg(name);
    case Kind::kDamaged:
    case Kind::kCanceled:
      break;
  }
  return detail.isEmpty()
             ? DocumentModel::tr("“%1” is damaged. Try to get or save it again.").arg(name)
             : DocumentModel::tr("“%1” is damaged in “%2”. Try to get or save it again.")
                   .arg(name, detail);
}

QString ToQString(const std::filesystem::path& path) {
  return QString::fromStdU16String(path.generic_u16string());
}

QString Describe(SaveError error, const QString& name) {
  switch (error) {
    case SaveError::kOriginalChanged:
      return DocumentModel::tr(
                 "Another program changed or removed “%1” after it was opened here. Open it again, "
                 "or save under another name.")
          .arg(name);
    case SaveError::kOutOfMemory:
      return DocumentModel::tr(
                 "There isn't enough memory to save “%1”. Close other programs and try again.")
          .arg(name);
    case SaveError::kCannotWrite:
      break;
  }
  return DocumentModel::tr(
             "“%1” can't be written. Check that the disk has space, that you may change files in "
             "this folder, and that no other program has the file open. An older file with this "
             "name is unchanged.")
      .arg(name);
}

QString Describe(const SaveNote& note) {
  using Kind = SaveNote::Kind;
  const QString object = QString::fromStdString(note.object);
  switch (note.kind) {
    case Kind::kSlicing:
      return DocumentModel::tr(
                 "Plate %1 was changed, so its G-code no longer fits and is removed. Slice it "
                 "again.")
          .arg(note.plate + 1);
    case Kind::kPainting:
      return DocumentModel::tr("“%1” loses its painting, because its shape was changed.")
          .arg(object);
    case Kind::kHeightSettings:
      return DocumentModel::tr(
                 "“%1” loses its layer heights, settings for certain heights and brim ears, "
                 "because its shape was changed.")
          .arg(object);
    case Kind::kText:
      return DocumentModel::tr(
                 "“%1” has text or a drawing whose shape was changed. Bambu Studio can't edit it "
                 "as text or a drawing anymore.")
          .arg(object);
    case Kind::kCutLink:
      return DocumentModel::tr(
                 "“%1” is no longer linked to the other pieces of the object that Bambu Studio "
                 "cut it from.")
          .arg(object);
    case Kind::kObjectSettings:
      return DocumentModel::tr("“%1” loses print settings of its own, because it is in a group.")
          .arg(object);
    case Kind::kNewFilaments:
      return DocumentModel::tr(
          "Some pasted parts use filaments that this project doesn't have. They get the first "
          "filament, and lose their painting.");
    case Kind::kLeftOutParts:
      return DocumentModel::tr(
                 "“%1” has parts that change how it is printed, such as holes. Only a Bambu "
                 "Studio project can have them, so they are left out.")
          .arg(object);
    case Kind::kUncutParts:
      return DocumentModel::tr(
                 "“%1” has holes or other parts that change how it is printed. Mulciber will find "
                 "them in this file, but other programs won't. For those, choose Cut Holes first.")
          .arg(object);
    case Kind::kFilaments:
      break;
  }
  return DocumentModel::tr(
      "Only a Bambu Studio project can have filaments. Their colors are saved instead.");
}

QString NoticeFor(const LoadedProject& project) {
  return project.is_from_newer_version
             ? DocumentModel::tr(
                   "This project is from a newer Bambu Studio than Mulciber was "
                   "tested with. Something may look wrong or be missing.")
             : QString();
}

// By its contents first, since 3MF files are zip files.
bool Is3mf(const std::filesystem::path& path) {
  std::array<char, 4> start{};
  std::ifstream(path, std::ios::binary).read(start.data(), start.size());
  return std::string_view(start.data(), start.size()) == "PK\x03\x04" ||
         QFileInfo(path).suffix().toLower() == "3mf";
}

// Runs on another thread.
std::variant<LoadedProject, ImportedFile, LoadError> ReadFile(const std::filesystem::path& path,
                                                              const PluginList& plugins,
                                                              LoadProgress& progress) {
  const auto start = std::chrono::steady_clock::now();
  const auto widen = [](auto result) {
    return std::visit(
        [](auto& value) {
          return std::variant<LoadedProject, ImportedFile, LoadError>(std::move(value));
        },
        result);
  };
  auto result =
      Is3mf(path) ? widen(LoadProject(path, progress)) : widen(ImportFile(plugins, path, progress));
  const auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - start);
  const auto* error = std::get_if<LoadError>(&result);
  qCInfo(lcDocument).nospace() << "read a ." << QFileInfo(path).suffix() << " file of "
                               << QFileInfo(path).size() << " bytes in " << duration.count()
                               << " ms, error "
                               << (error != nullptr ? static_cast<int>(error->kind) : -1);
  return result;
}

// For something that says nothing about plates.
Scene OnUsualPlate(const Scene& scene) {
  return WithBed(scene, UserSettings::Instance().settings().plates.default_bed, true);
}

// Without objects.
Scene NewScene() { return OnUsualPlate({}); }

}  // namespace

void DocumentModel::UseClipboard(std::shared_ptr<Clipboard> clipboard) {
  if (clipboard_) {
    disconnect(clipboard_.get(), nullptr, this, nullptr);
  }
  clipboard_ = std::move(clipboard);
  connect(clipboard_.get(), &Clipboard::changed, this, &DocumentModel::canPasteChanged);
  emit canPasteChanged();
}

void DocumentModel::UseRecovery(std::filesystem::path folder, std::chrono::milliseconds delay) {
  SharedRecovery() = {std::move(folder), delay};
}

DocumentModel::DocumentModel(QObject* parent) : QObject(parent) {
  document_.Reset(NewScene());
  saved_scene_ = scene();
  UpdateOrigin();
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &DocumentModel::UpdateOrigin);
  constexpr int kProgressIntervalMs = 100;
  progress_timer_.setInterval(kProgressIntervalMs);
  connect(&progress_timer_, &QTimer::timeout, this, &DocumentModel::loadingProgressChanged);
  connect(&Plugins::Instance(), &Plugins::changed, this, &DocumentModel::pluginsChanged);
  connect(&checker_, &MeshChecker::checked, this, &DocumentModel::meshesChecked);
  connect(&plate_checker_, &PlateChecker::checked, this, &DocumentModel::platesChecked);
  const auto limit_undo = [this] {
    constexpr std::size_t kBytesPerMib = 1 << 20;
    document_.SetUndoMemory(
        static_cast<std::size_t>(UserSettings::Instance().settings().undo_memory_mib) *
        kBytesPerMib);
    // Steps may have been forgotten.
    emit changed();
  };
  limit_undo();
  connect(&UserSettings::Instance(), &UserSettings::undoMemoryChanged, this, limit_undo);

  UseClipboard(Clipboard::Shared());
  recovery_delay_ = SharedRecovery().delay;
  recovery_timer_.setSingleShot(true);
  connect(&recovery_timer_, &QTimer::timeout, this, &DocumentModel::WriteRecovery);
  connect(this, &DocumentModel::changed, this, &DocumentModel::ScheduleRecovery);

  constexpr std::chrono::seconds kFileInterval{2};
  file_timer_.setInterval(kFileInterval);
  connect(&file_timer_, &QTimer::timeout, this, &DocumentModel::checkFile);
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

DocumentModel::~DocumentModel() {
  // The thread that loads doesn't use this object, but should stop soon.
  if (progress_) {
    progress_->canceled = true;
  }
  // The user has saved, or didn't want to.
  if (recovery_) {
    recovery_->Remove();
  }
}

double DocumentModel::loadingProgress() const { return progress_ ? progress_->fraction.load() : 0; }

void DocumentModel::open(const QUrl& file) { Open(file, {}); }

void DocumentModel::openAgain(const QUrl& file, double millimeters, int up) {
  if (millimeters > 0 && up >= 0 && up <= static_cast<int>(Up::kMinusX)) {
    Open(file, ImportChoice{.millimeters_per_unit = millimeters, .up = static_cast<Up>(up)});
  }
}

QUrl DocumentModel::importedFile() const {
  return import_ && path_.empty() ? QUrl::fromLocalFile(ToQString(source_path_)) : QUrl();
}

void DocumentModel::Open(const QUrl& file, const std::optional<ImportChoice>& choice) {
  if (!saving_name_.isEmpty()) {
    return;
  }
  cancelOpening();
  imported_.reset();
  const QFileInfo info(file.toLocalFile());
  if (!file.isLocalFile()) {
    emit openFailed(tr("Only files on this computer can be opened."));
    return;
  }
  opening_timer_.start();
  is_opened_ = false;
  const std::filesystem::path path = info.filesystemAbsoluteFilePath();
  Read(path, info.fileName(),
       [this, path, choice](OpenResult result) { FinishOpening(path, std::move(result), choice); });
  opening_path_ = path;
}

void DocumentModel::Read(const std::filesystem::path& path, const QString& name,
                         std::function<void(OpenResult)> finish) {
  progress_ = std::make_shared<LoadProgress>();
  loading_name_ = name;
  progress_timer_.start();
  emit loadingNameChanged();

  auto promise = std::make_shared<QPromise<OpenResult>>();
  promise->future().then(
      this, [this, progress = progress_, finish = std::move(finish)](QFuture<OpenResult> future) {
        // Another file may have been chosen since.
        if (progress != progress_) {
          return;
        }
        progress_.reset();
        progress_timer_.stop();
        loading_name_.clear();
        opening_path_.clear();
        emit loadingNameChanged();
        finish(future.takeResult());
        ContinueAdding();
      });
  promise->start();
  QThreadPool::globalInstance()->start(
      [promise, progress = progress_, path, plugins = shared_plugins()] {
        promise->addResult(ReadFile(path, *plugins, *progress));
        promise->finish();
      });
}

const ImportedFile* DocumentModel::AddedFile::Unitless() const {
  const auto* const imported = result ? std::get_if<ImportedFile>(&*result) : nullptr;
  return imported != nullptr && imported->NeedsUnit() ? imported : nullptr;
}

void DocumentModel::add(const QList<QUrl>& files, const QPointF& spot) {
  for (const QUrl& file : files) {
    AddedFile& added = adding_.emplace_back();
    added.path = QFileInfo(file.toLocalFile()).filesystemAbsoluteFilePath();
    added.target = {spot.x(), spot.y(), 0};
    if (!file.isLocalFile()) {
      added.path = file.fileName().toStdWString();
      added.result = LoadError{LoadError::Kind::kCannotOpen, {}};
    }
  }
  ContinueAdding();
}

void DocumentModel::ContinueAdding() {
  if (adding_.empty() || progress_ || imported_) {
    return;
  }
  const auto next =
      std::ranges::find_if(adding_, [](const AddedFile& file) { return !file.result.has_value(); });
  if (next != adding_.end()) {
    const auto index = static_cast<std::size_t>(next - adding_.begin());
    const QString name = ToQString(next->path.filename());
    Read(next->path,
         adding_.size() == 1 ? name
                             : tr("%1 (%2 of %3)").arg(name).arg(index + 1).arg(adding_.size()),
         [this, index](OpenResult result) { adding_.at(index).result = std::move(result); });
    return;
  }
  const auto unitless = std::ranges::find_if(adding_, &AddedFile::Unitless);
  if (unitless != adding_.end()) {
    emit unitNeeded(ToQString(unitless->path.filename()),
                    static_cast<int>(std::ranges::count_if(adding_, &AddedFile::Unitless)));
  } else {
    FinishAdding(1);
  }
}

double DocumentModel::unitlessSize() const {
  double size = imported_ ? imported_->LargestSide() : 0;
  for (const AddedFile& file : adding_) {
    if (const ImportedFile* const unitless = file.Unitless(); !imported_ && unitless != nullptr) {
      size = std::max(size, unitless->LargestSide());
    }
  }
  return size;
}

void DocumentModel::FinishAdding(double millimeters_per_unit) {
  std::vector<AddedFile> files = std::exchange(adding_, {});
  std::vector<Model> models;
  QStringList notices;
  QStringList problems;
  for (AddedFile& file : files) {
    if (!file.result) {
      continue;
    }
    if (const auto* error = std::get_if<LoadError>(&*file.result)) {
      problems.append(Describe(*error, ToQString(file.path.filename())));
    } else if (const auto* imported = std::get_if<ImportedFile>(&*file.result)) {
      for (const std::string& warning : imported->warnings) {
        notices.append(QString::fromStdString(warning));
      }
      const double unit =
          imported->NeedsUnit() ? millimeters_per_unit : imported->millimeters_per_unit.value_or(1);
      models.push_back({PlaceImported(*imported, unit), file.target});
    } else {
      auto& project = std::get<LoadedProject>(*file.result);
      if (const QString notice = NoticeFor(project); !notice.isEmpty()) {
        notices.append(notice);
      }
      models.push_back({std::move(project.scene), file.target});
    }
  }
  if (!models.empty()) {
    Added result =
        WithModels(*scene(), models, [this] { return document_.NewId(); }, PlaceOptions());
    Apply(models.size() == 1 ? tr("Add File") : tr("Add Files"), std::move(result.scene),
          std::move(result.added));
    notices.removeDuplicates();
    emit added(notices.join('\n'));
  }
  if (!problems.isEmpty()) {
    emit addingFailed(problems.join("\n\n"));
  }
}

bool DocumentModel::isProject(const QUrl& file) const {
  return file.isLocalFile() && Is3mf(QFileInfo(file.toLocalFile()).filesystemAbsoluteFilePath());
}

int DocumentModel::plateNear(const QPointF& spot) const {
  return static_cast<int>(NearestPlate(*scene(), {spot.x(), spot.y(), 0})) + 1;
}

void DocumentModel::LogShown() {
  // The call may be about an earlier file.
  if (is_opened_ && opening_timer_.isValid()) {
    qCInfo(lcDocument) << "shown" << opening_timer_.elapsed() << "ms after it was chosen,"
                       << triangleCount() << "triangles";
    opening_timer_.invalidate();
  }
}

void DocumentModel::cancelOpening() {
  adding_.clear();
  if (!progress_) {
    return;
  }
  progress_->canceled = true;
  progress_.reset();
  progress_timer_.stop();
  loading_name_.clear();
  opening_path_.clear();
  emit loadingNameChanged();
}

void DocumentModel::FinishOpening(const std::filesystem::path& path, OpenResult result,
                                  const std::optional<ImportChoice>& choice) {
  if (const auto* error = std::get_if<LoadError>(&result)) {
    emit openFailed(Describe(*error, ToQString(path.filename())));
    return;
  }
  if (auto* imported = std::get_if<ImportedFile>(&result)) {
    imported_ = std::move(*imported);
    imported_path_ = path;
    if (choice) {
      FinishImporting(choice->millimeters_per_unit, choice->up);
    } else if (imported_->NeedsUnit()) {
      opening_timer_.invalidate();
      emit unitNeeded(ToQString(path.filename()), 1);
    } else {
      FinishImporting(imported_->millimeters_per_unit.value_or(1));
    }
    return;
  }
  auto& project = std::get<LoadedProject>(result);
  const QString notice = NoticeFor(project);
  source_path_.clear();
  import_.reset();
  stamp_ = project.stamp;
  base_ = {path, project.stamp};
  index_ = project.is_own_project ? nullptr : project.index;
  Show(project.has_bed ? std::move(project.scene) : OnUsualPlate(project.scene), path);
  is_opened_ = true;
  emit opened(notice);
}

void DocumentModel::chooseUnit(double millimeters) {
  if (imported_ && saving_name_.isEmpty()) {
    if (millimeters > 0) {
      FinishImporting(millimeters);
    } else {
      imported_.reset();
    }
    ContinueAdding();
  } else if (!imported_ && millimeters > 0) {
    FinishAdding(millimeters);
  } else if (!imported_) {
    adding_.clear();
  }
}

void DocumentModel::FinishImporting(double millimeters_per_unit, Up up) {
  if (!imported_) {
    return;
  }
  const ImportedFile file = *std::move(imported_);
  imported_.reset();
  QStringList notices;
  for (const std::string& warning : file.warnings) {
    notices.append(QString::fromStdString(warning));
  }
  source_path_ = imported_path_;
  import_ = {.millimeters_per_unit = millimeters_per_unit, .up = up, .size = file.LargestSide()};
  stamp_.reset();
  base_ = {};
  index_.reset();
  Show(OnUsualPlate(PlaceImported(file, millimeters_per_unit, up)), {});
  is_opened_ = true;
  emit opened(notices.join('\n'));
}

void DocumentModel::Show(Scene scene, const std::filesystem::path& path) {
  document_.Reset(std::move(scene));
  if (options_.pivot == Pivot::kPoint) {
    setPivot(static_cast<int>(Pivot::kSelection));  // The point was about the old objects.
  }
  placed_origin_.reset();
  SetWorkPlane(std::nullopt);
  path_ = path;
  saved_scene_ = document_.scene();
  is_unsaved_ = false;
  ++state_number_;
  UseStamp(stamp_);
  SceneChanged();
}

bool DocumentModel::canOpen(const QUrl& file) const {
  const QString extension = QFileInfo(file.toLocalFile()).suffix().toLower();
  return extension == "3mf" ||
         std::ranges::any_of(plugins().plugins(), [&extension](const PluginInfo& plugin) {
           return plugin.Reads(extension.toStdString());
         });
}

bool DocumentModel::isFolder(const QUrl& file) {
  return file.isLocalFile() && QFileInfo(file.toLocalFile()).isDir();
}

QList<QUrl> DocumentModel::withoutFolders(const QList<QUrl>& files) const {
  QList<QUrl> result;
  for (const QUrl& file : files) {
    if (!isFolder(file)) {
      result.append(file);
      continue;
    }
    const QDir folder(file.toLocalFile());
    for (const QString& name : folder.entryList(QDir::Files, QDir::Name | QDir::IgnoreCase)) {
      const QUrl inside = QUrl::fromLocalFile(folder.filePath(name));
      if (canOpen(inside)) {
        result.append(inside);
      }
    }
  }
  return result;
}

QStringList DocumentModel::nameFilters() const {
  QStringList all = {"*.3mf"};
  QStringList filters = {tr("3MF files (%1)").arg("*.3mf")};
  for (const PluginInfo& plugin : plugins().plugins()) {
    if (!plugin.imports) {
      continue;
    }
    for (const PluginInfo::Format& format : plugin.formats) {
      QStringList patterns;
      for (const std::string& extension : format.extensions) {
        patterns.append("*." + QString::fromStdString(extension));
      }
      all.append(patterns);
      filters.append(
          tr("%1 files (%2)").arg(QString::fromStdString(format.name), patterns.join(' ')));
    }
  }
  // Several plugins may open the same format.
  all.removeDuplicates();
  filters.removeDuplicates();
  filters.prepend(tr("3D models (%1)").arg(all.join(' ')));
  filters.append(tr("All files (*)"));
  return filters;
}

QString DocumentModel::displayName() const {
  return path_.empty() ? ToQString(source_path_.filename()) : fileName();
}

QUrl DocumentModel::suggestedUrl() const {
  if (path_.empty() && !source_path_.empty()) {
    std::filesystem::path path = source_path_;
    return QUrl::fromLocalFile(ToQString(path.replace_extension(".3mf")));
  }
  return fileUrl();
}

QString DocumentModel::fileName() const { return ToQString(path_.filename()); }

QUrl DocumentModel::fileUrl() const {
  return path_.empty() ? QUrl() : QUrl::fromLocalFile(ToQString(path_));
}

QUrl DocumentModel::OpenedFile() const {
  if (!opening_path_.empty()) {
    return QUrl::fromLocalFile(ToQString(opening_path_));
  }
  if (imported_) {
    return QUrl::fromLocalFile(ToQString(imported_path_));
  }
  const std::filesystem::path& path = path_.empty() ? source_path_ : path_;
  return path.empty() ? QUrl() : QUrl::fromLocalFile(ToQString(path));
}

void DocumentModel::clear() {
  if (!saving_name_.isEmpty()) {
    return;
  }
  cancelOpening();
  imported_.reset();
  source_path_.clear();
  import_.reset();
  stamp_.reset();
  base_ = {};
  index_.reset();
  Show(NewScene(), {});
}

void DocumentModel::save() {
  if (path_.empty() || !saving_name_.isEmpty()) {
    return;
  }
  // If it is gone, nothing can be lost by writing it.
  const auto now = FileStamp::Of(path_);
  if (now && now != stamp_) {
    found_stamp_ = now;
    emit saveConflict();
  } else if (hasChanges() || !now) {
    StartSaving(path_);
  } else {
    emit saved();
  }
}

void DocumentModel::saveAs(const QUrl& file) {
  if (!saving_name_.isEmpty()) {
    return;
  }
  if (!file.isLocalFile()) {
    emit saveFailed(tr("Files can only be saved on this computer."));
    return;
  }
  const std::filesystem::path path = QFileInfo(file.toLocalFile()).filesystemAbsoluteFilePath();
  if (path == path_) {
    save();
  } else {
    StartSaving(path);
  }
}

void DocumentModel::StartSaving(const std::filesystem::path& path) {
  if (scene()->objects.empty()) {
    emit saveFailed(tr("There are no objects to save."));
    return;
  }
  const bool has_base = FindBase();
  if (hasChanges() || !has_base) {
    QStringList notes;
    if (!has_base) {
      notes.append(
          tr("Another program changed or removed “%1”, so what only that file had can't be "
             "kept: print settings, filaments and everything else from Bambu Studio.")
              .arg(fileName()));
    }
    for (const SaveNote& note :
         NotesFor(*scene(), *saved_scene_, has_base ? index_.get() : nullptr)) {
      notes.append(Describe(note));
    }
    if (!notes.isEmpty()) {
      unanswered_path_ = path;
      emit saveQuestion(notes);
      return;
    }
  }
  SaveNow(path);
}

void DocumentModel::continueSaving(bool save) {
  const auto path = std::exchange(unanswered_path_, std::nullopt);
  if (path && save && saving_name_.isEmpty()) {
    SaveNow(*path);
  }
}

bool DocumentModel::FindBase() {
  if (!index_ || FileStamp::Of(base_.path) == base_.stamp) {
    return true;
  }
  const auto stamp = recovery_ && recovery_index_ ? FileStamp::Of(recovery_->copy()) : std::nullopt;
  if (!stamp) {
    return false;
  }
  base_ = {recovery_->copy(), *stamp};
  index_ = recovery_index_;
  return true;
}

void DocumentModel::keepVersion() {
  known_stamp_ = found_stamp_;
  if (was_changed_outside_) {
    was_changed_outside_ = false;
    emit outsideChangeFound();
  }
}

void DocumentModel::replaceFile() {
  if (path_.empty() || !saving_name_.isEmpty()) {
    return;
  }
  UseStamp(FileStamp::Of(path_));
  is_unsaved_ = true;
  emit changed();
  StartSaving(path_);
}

void DocumentModel::UseStamp(const std::optional<FileStamp>& found) {
  found_stamp_ = found;
  keepVersion();
}

void DocumentModel::checkFile() {
  if (path_.empty() || is_checking_file_ || !saving_name_.isEmpty()) {
    return;
  }
  is_checking_file_ = true;
  // A drive that is far away or asleep may take long to answer.
  auto promise = std::make_shared<QPromise<std::optional<FileStamp>>>();
  promise->future().then(
      this, [this, path = path_, stamp = stamp_](const std::optional<FileStamp>& now) {
        is_checking_file_ = false;
        if (path != path_ || stamp != stamp_ || !saving_name_.isEmpty()) {
          return;
        }
        // The other program may still be writing, so it has to be the same twice.
        const bool is_settled = now == found_stamp_;
        found_stamp_ = now;
        if (now && now == stamp_) {
          keepVersion();
        } else if (now && is_settled && now != known_stamp_ && !was_changed_outside_) {
          was_changed_outside_ = true;
          emit outsideChangeFound();
        }
      });
  promise->start();
  QThreadPool::globalInstance()->start([promise, path = path_] {
    promise->addResult(FileStamp::Of(path));
    promise->finish();
  });
}

QVariantList DocumentModel::findRecoverable() {
  recoverable_ = SharedRecovery().folder.empty()
                     ? std::vector<std::unique_ptr<RecoveryFolder>>()
                     : RecoveryFolder::FindLeft(SharedRecovery().folder);
  QVariantList result;
  for (const auto& folder : recoverable_) {
    const RecoverySource& source = folder->source();
    const std::filesystem::path& named = source.path.empty() ? source.source_path : source.path;
    result.append(
        QVariantMap{{"id", folder->name()},
                    {"name", named.empty() ? tr("Untitled") : ToQString(named.filename())},
                    {"time", QLocale().toString(folder->TimeOfCopy(), QLocale::ShortFormat)}});
  }
  return result;
}

void DocumentModel::deleteRecoverable(const QString& id) {
  std::erase_if(recoverable_, [&id](const std::unique_ptr<RecoveryFolder>& folder) {
    if (folder->name() != id) {
      return false;
    }
    folder->Remove();
    return true;
  });
}

void DocumentModel::recoverFrom(DocumentModel* other, const QString& id) {
  const auto found = std::ranges::find(other->recoverable_, id, &RecoveryFolder::name);
  if (found != other->recoverable_.end()) {
    recoverable_.push_back(std::move(*found));
    other->recoverable_.erase(found);
    recover(id);
  }
}

void DocumentModel::recover(const QString& id) {
  const auto found = std::ranges::find(recoverable_, id, &RecoveryFolder::name);
  if (found == recoverable_.end() || !saving_name_.isEmpty()) {
    return;
  }
  const std::shared_ptr<std::unique_ptr<RecoveryFolder>> folder =
      std::make_shared<std::unique_ptr<RecoveryFolder>>(std::move(*found));
  recoverable_.erase(found);
  cancelOpening();
  imported_.reset();
  opening_timer_.invalidate();
  const std::filesystem::path& path = (*folder)->source().path;
  Read((*folder)->copy(), path.empty() ? tr("Untitled") : ToQString(path.filename()),
       [this, folder](OpenResult result) {
         FinishRecovering(std::move(*folder), std::move(result));
       });
}

void DocumentModel::FinishRecovering(std::unique_ptr<RecoveryFolder> folder, OpenResult result) {
  auto* const project = std::get_if<LoadedProject>(&result);
  if (project == nullptr) {
    const auto* const error = std::get_if<LoadError>(&result);
    emit openFailed(Describe(error != nullptr ? *error : LoadError{}, tr("the recovery copy")));
    return;
  }
  const RecoverySource source = folder->source();
  source_path_ = source.source_path;
  import_.reset();
  stamp_ = source.stamp;
  Show(std::move(project->scene), source.path);
  // From here on, this is the document that has the copy.
  if (recovery_) {
    recovery_->Remove();
  }
  recovery_ = std::move(folder);
  base_ = {recovery_->copy(), project->stamp};
  index_ = project->is_own_project ? nullptr : project->index;
  recovery_index_ = index_;
  recovery_scene_ = scene();
  is_unsaved_ = true;
  is_opened_ = true;
  emit changed();
  emit opened(tr("This is your unsaved work from before Mulciber stopped. Save it to keep it."));
  checkFile();
}

void DocumentModel::ScheduleRecovery() {
  if (SharedRecovery().folder.empty() || is_sample_) {
    return;
  }
  if (!hasChanges()) {
    recovery_timer_.stop();
    if (recovery_) {
      recovery_->Clear(base_.path);
    }
    recovery_scene_.reset();
    recovery_index_.reset();
    recovery_delay_ = SharedRecovery().delay;
  } else if (scene() != recovery_scene_ && !recovery_timer_.isActive() && !is_writing_recovery_) {
    recovery_timer_.start(recovery_delay_);
  }
}

void DocumentModel::WriteRecovery() {
  if (!hasChanges() || is_writing_recovery_ || scene()->objects.empty()) {
    return;
  }
  if (!recovery_) {
    recovery_ = RecoveryFolder::Create(SharedRecovery().folder);
  }
  is_writing_recovery_ = true;
  const std::filesystem::path file =
      recovery_ ? recovery_->NextFile(base_.path) : std::filesystem::path();
  // Where the rest of the file may be. If another program changed it, the last copy has that.
  std::vector<std::pair<ProjectIndexPtr, Base>> bases;
  if (index_) {
    bases.emplace_back(index_, base_);
  }
  if (recovery_ && recovery_index_) {
    if (const auto stamp = FileStamp::Of(recovery_->copy())) {
      bases.emplace_back(recovery_index_, Base{recovery_->copy(), *stamp});
    }
  }
  using Result = std::pair<SaveResult, std::chrono::milliseconds>;
  auto promise = std::make_shared<QPromise<Result>>();
  promise->future().then(
      this, [this, file, scene = scene(), state = state_number_](const Result& result) {
        FinishRecovery(file, scene, state, result.first, result.second);
      });
  promise->start();
  SavingThread().start([promise, file, scene = scene(), bases = std::move(bases),
                        version = QCoreApplication::applicationVersion().toStdString()] {
    const auto start = std::chrono::steady_clock::now();
    SaveResult result{SaveError::kCannotWrite, std::nullopt, nullptr};
    if (!file.empty()) {
      result.error = SaveError::kOriginalChanged;
      for (const auto& [index, base] : bases) {
        auto updated = UpdateProject(*scene, *index, base.path, base.stamp, file);
        const auto* const error = std::get_if<SaveError>(&updated);
        result.error = error != nullptr ? std::optional(*error) : std::nullopt;
        if (error == nullptr) {
          result.index = std::get<ProjectIndexPtr>(std::move(updated));
        }
        if (result.error != SaveError::kOriginalChanged) {
          break;
        }
      }
      if (result.error == SaveError::kOriginalChanged) {
        // Better without the print settings than not at all.
        result.error = WriteProject(*scene, file, version);
      }
    }
    const auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start);
    promise->addResult(Result(std::move(result), duration));
    promise->finish();
  });
}

void DocumentModel::FinishRecovery(const std::filesystem::path& file, const ScenePtr& scene,
                                   int state, const SaveResult& result,
                                   std::chrono::milliseconds duration) {
  is_writing_recovery_ = false;
  // Large projects take longer, and should keep the computer busy only a small part of the time.
  constexpr std::chrono::milliseconds kLongest = std::chrono::seconds(90);
  recovery_delay_ = std::min(kLongest, std::max(SharedRecovery().delay * 2, duration * 20));
  // Another file may have been opened since, or everything saved.
  const bool is_wanted = hasChanges() && state == state_number_;
  if (!is_wanted) {
    std::error_code ignored;
    std::filesystem::remove(file, ignored);
  } else if (!result.error && recovery_ &&
             recovery_->SetCopy(file, {path_, stamp_, source_path_}, base_.path)) {
    recovery_scene_ = scene;
    recovery_index_ = result.index;
    has_recovery_failed_ = false;
    qCInfo(lcDocument) << "wrote a recovery copy in" << duration.count() << "ms";
  } else if (!has_recovery_failed_) {
    has_recovery_failed_ = true;
    qCWarning(lcDocument) << "can't write a recovery copy, error"
                          << (result.error ? static_cast<int>(*result.error) : -1);
    emit recoveryFailed();
  }
  ScheduleRecovery();
}

void DocumentModel::SaveNow(const std::filesystem::path& path) {
  saving_name_ = ToQString(path.filename());
  emit savingNameChanged();

  auto promise = std::make_shared<QPromise<SaveResult>>();
  promise->future().then(this, [this, path, scene = scene()](const SaveResult& result) {
    FinishSaving(path, scene, result);
  });
  promise->start();
  const ProjectIndexPtr index = FindBase() ? index_ : nullptr;
  SavingThread().start([promise, path, scene = scene(), index, has_changes = hasChanges(),
                        original = base_.path, stamp = base_.stamp,
                        version = QCoreApplication::applicationVersion().toStdString()] {
    SaveResult result{std::nullopt, std::nullopt, index};
    if (!index) {
      result.error = WriteProject(*scene, path, version);
    } else if (!has_changes) {
      result.error = CopyProject(original, stamp, path);
    } else {
      auto updated = UpdateProject(*scene, *index, original, stamp, path);
      if (const auto* error = std::get_if<SaveError>(&updated)) {
        result.error = *error;
      } else {
        result.index = std::get<ProjectIndexPtr>(std::move(updated));
      }
    }
    result.stamp = FileStamp::Of(path);
    promise->addResult(std::move(result));
    promise->finish();
  });
}

void DocumentModel::FinishSaving(const std::filesystem::path& path, const ScenePtr& scene,
                                 const SaveResult& result) {
  const QString name = std::exchange(saving_name_, {});
  emit savingNameChanged();
  qCInfo(lcDocument) << "saved, error" << (result.error ? static_cast<int>(*result.error) : -1);
  if (result.error) {
    // What can't be written is the new file, but what may have changed is the original.
    emit saveFailed(
        Describe(*result.error, *result.error == SaveError::kOriginalChanged ? fileName() : name));
    return;
  }
  path_ = path;
  stamp_ = result.stamp;
  base_ = {path, stamp_.value_or(FileStamp{})};
  index_ = result.index;
  saved_scene_ = scene;
  is_unsaved_ = false;
  ++state_number_;
  UseStamp(stamp_);
  emit changed();
  emit saved();
}

int DocumentModel::objectCount() const {
  std::size_t count = 0;
  for (const Object& object : scene()->objects) {
    count += object.instances.size();
  }
  return static_cast<int>(count);
}

qint64 DocumentModel::triangleCount() const {
  std::size_t count = 0;
  for (const Object& object : scene()->objects) {
    for (const Part& part : object.parts) {
      count += part.mesh->triangles().size() * object.instances.size();
    }
  }
  return static_cast<qint64>(count);
}

QString DocumentModel::undoName() const { return ToQString(document_.undo_name()); }

QString DocumentModel::redoName() const { return ToQString(document_.redo_name()); }

void DocumentModel::addBox() {
  AddPrimitive(PrimitiveShape::kBox, {scene()->bed.width_mm / 2, scene()->bed.depth_mm / 2, 0});
}

void DocumentModel::addTestSphere(int triangles) {
  // MakeSphere gives 2 * segments * (rings - 1) triangles. Twice as many segments as rings makes
  // them roughly square.
  const auto rings =
      std::max<std::size_t>(3, static_cast<std::size_t>(std::lround(std::sqrt(triangles / 4.0))));
  Part part;
  part.name = tr("Test Sphere").toStdString();
  part.mesh = MakeSphere(80, rings * 2, rings + 1);
  Add(std::move(part), {});
}

void DocumentModel::becomeSample() {
  UseClipboard(std::make_shared<Clipboard>());  // What the user copied stays.
  is_sample_ = true;
  const double x = scene()->bed.width_mm / 2;
  const double y = scene()->bed.depth_mm / 2;
  constexpr double kApart = 30;
  AddPrimitive(PrimitiveShape::kBox, {x - kApart, y, 0});
  AddPrimitive(PrimitiveShape::kCone, {x, y + kApart, 0});
  AddPrimitive(PrimitiveShape::kSphere, {x + kApart, y, 0});
  clearSelection();
}

void DocumentModel::SetSelection(Selection selection) {
  Select(std::move(selection), std::nullopt);
}

void DocumentModel::SelectPart(const InstanceId& instance, std::size_t part) {
  Select({instance}, part);
}

const Object* DocumentModel::SelectedObject() const {
  if (selection_.empty() || selection_.begin()->object != selection_.rbegin()->object) {
    return nullptr;
  }
  const auto object = std::ranges::find(scene()->objects, selection_.begin()->object, &Object::id);
  return object != scene()->objects.end() ? &*object : nullptr;
}

void DocumentModel::Select(Selection selection, std::optional<std::size_t> part) {
  std::erase_if(selection, [this](const InstanceId& id) {
    const auto object = std::ranges::find(scene()->objects, id.object, &Object::id);
    return object == scene()->objects.end() || id.index >= object->instances.size() ||
           object->instances[id.index].is_hidden || object->instances[id.index].is_locked ||
           isolated_out_.contains(id);
  });
  if (selection.size() != 1) {
    part.reset();
  }
  if (part) {
    const auto object = std::ranges::find(scene()->objects, selection.begin()->object, &Object::id);
    if (object->parts.size() < 2 || *part >= object->parts.size() || !CanEditParts(*object)) {
      part.reset();
    }
    part_count_ = object->parts.size();
  }
  const bool is_other = selection != selection_ || part != selected_part_;
  selection_ = std::move(selection);
  UsePart(part);
  if (is_other) {
    std::erase_if(selection_order_,
                  [this](const InstanceId& id) { return !selection_.contains(id); });
    for (const InstanceId& id : selection_) {
      if (std::ranges::find(selection_order_, id) == selection_order_.end()) {
        selection_order_.push_back(id);
      }
    }
    UpdateSelectionBounds();
    emit selectionChanged();
    emit primitiveChanged();
    emit selectedShapesChanged();
  }
}

void DocumentModel::UsePart(std::optional<std::size_t> part) {
  selected_part_ = part;
  arranged_scene_.reset();
  if (part) {
    if (auto alone = WithOnlyPart(*scene(), *selection_.begin(), *part)) {
      arranged_scene_ = std::make_shared<const Scene>(*std::move(alone));
    }
  }
}

void DocumentModel::UpdateSelectionBounds() {
  const std::optional<Bounds> bounds = ExactBounds(*arranged_scene(), selection_);
  std::optional<Vec3d> size;
  if (bounds && options_.uses_object_axes) {
    // The point doesn't matter for the size, and is quicker than looking for the middle.
    const Frames frames = MakeFrames(*arranged_scene(), selection_,
                                     {.pivot = Pivot::kPoint, .uses_object_axes = true});
    size = SizeIn(*arranged_scene(), selection_, frames.begin()->second);
  } else if (bounds && !options_.plane) {
    size = bounds->size();
  }
  std::optional<Bounds> on_plane;
  if (const auto to_plane = options_.plane ? options_.plane->Inverse() : std::nullopt) {
    on_plane = ExactBoundsAfter(*to_plane, *arranged_scene(), selection_);
  }
  if (on_plane && !options_.uses_object_axes) {
    size = on_plane->size();
  }
  const QList<double> sizes = size ? QList<double>{size->x, size->y, size->z} : QList<double>();
  if (bounds != selection_bounds_ || sizes != selection_size_ || on_plane != bounds_on_plane_) {
    bounds_on_plane_ = on_plane;
    selection_bounds_ = bounds;
    selection_size_ = sizes;
    emit selectionBoundsChanged();
  }
}

QList<double> DocumentModel::selectionPosition() const {
  if (!selection_bounds_ || selection_.empty()) {
    return {};
  }
  if (bounds_on_plane_) {
    const Vec3d middle = bounds_on_plane_->center();
    return {middle.x, middle.y, bounds_on_plane_->minimum.z};
  }
  const InstanceId& first = *selection_.begin();
  const auto object = std::ranges::find(scene()->objects, first.object, &Object::id);
  if (object == scene()->objects.end() || first.index >= object->instances.size()) {
    return {};
  }
  const Vec3d position =
      selection_bounds_->center() - ZeroOf(object->instances.at(first.index).plate);
  return {position.x, position.y,
          selection_bounds_->minimum.z - ZeroOf(object->instances.at(first.index).plate).z};
}

QList<double> DocumentModel::selectionSize() const { return selection_size_; }

void DocumentModel::setPivot(int pivot) {
  const auto chosen = static_cast<Pivot>(std::clamp(pivot, 0, 2));
  if (chosen != options_.pivot) {
    options_.pivot = chosen;
    emit arrangeOptionsChanged();
  }
}

void DocumentModel::UsePivotPoint(const Vec3d& point) {
  options_.pivot = Pivot::kPoint;
  options_.point = point;
  emit arrangeOptionsChanged();
}

void DocumentModel::setUsesObjectAxes(bool value) {
  if (value != options_.uses_object_axes) {
    options_.uses_object_axes = value;
    emit arrangeOptionsChanged();
    UpdateSelectionBounds();
  }
}

std::vector<Color> DocumentModel::SavedFilaments() const {
  return index_ ? index_->scene.filaments : std::vector<Color>();
}

void DocumentModel::CommitChange(const QString& name, Scene scene) {
  if (!selection_.empty()) {
    Commit(name, WithPlatesUnder(std::move(scene), selection_));
  }
}

std::optional<Scene> DocumentModel::WithArranged(Scene arranged) const {
  return selected_part_ ? WithPartArranged(*scene(), *selection_.begin(), *selected_part_, arranged)
                        : std::optional(std::move(arranged));
}

void DocumentModel::CommitArranged(const QString& name, Scene arranged) {
  if (auto scene = WithArranged(std::move(arranged))) {
    CommitChange(name, *std::move(scene));
  }
}

void DocumentModel::TransformSelection(const Matrix4& change, const QString& name) {
  if (auto scene = Transformed(*arranged_scene(), selection_, change)) {
    CommitArranged(name, *std::move(scene));
  }
}

void DocumentModel::TransformInFrames(const Frames& frames, const Matrix4& change,
                                      const QString& name) {
  if (change == Matrix4()) {
    return;  // Going into the frames and back would still change the last digits.
  }
  if (auto scene = TransformedIn(*arranged_scene(), frames, change)) {
    CommitArranged(name, *std::move(scene));
  }
}

void DocumentModel::moveSelectionTo(int axis, double millimeters) {
  const QList<double> position = selectionPosition();
  if (axis >= 0 && axis < position.size()) {
    const Vec3d along =
        options_.plane.value_or(Matrix4()).TransformVector(Direction(static_cast<Axis>(axis)));
    TransformSelection(Matrix4::Translation(along * (millimeters - position[axis])), tr("Move"));
  }
}

void DocumentModel::rotateSelection(int axis, double degrees) {
  if (axis >= 0 && axis < 3) {
    TransformInFrames(SelectionFrames(), RotationAround(static_cast<Axis>(axis), degrees, {}),
                      tr("Rotate"));
  }
}

void DocumentModel::scaleSelection(int axis, double factor, bool proportional) {
  // Negative factors would mirror.
  if (axis >= 0 && axis < 3 && factor > 0) {
    const Vec3d one{1, 1, 1};
    const Vec3d factors =
        proportional ? one * factor : one + Direction(static_cast<Axis>(axis)) * (factor - 1);
    TransformInFrames(SelectionFrames(), ScalingAround(factors, {}), tr("Scale"));
  }
}

void DocumentModel::mirrorSelection(int axis) {
  if (axis >= 0 && axis < 3) {
    const Vec3d factors = Vec3d{1, 1, 1} - Direction(static_cast<Axis>(axis)) * 2;
    TransformInFrames(SelectionFrames(), ScalingAround(factors, {}), tr("Mirror"));
  }
}

void DocumentModel::settleSelection() {
  CommitArranged(tr("Settle"),
                 PlacedOnPlate(*arranged_scene(), selection_, PlaceOptions().ground_mm));
}

void DocumentModel::alignSelection(int axis, int side) {
  if (selection_.size() >= 2 && axis >= 0 && axis < 3 && side >= 0 && side < 3) {
    CommitChange(tr("Align"), Aligned(*scene(), selection_, selection_order_.front(),
                                      static_cast<Axis>(axis), static_cast<AlignSide>(side)));
  }
}

void DocumentModel::spaceSelectionEvenly(int axis) {
  if (selection_.size() >= 3 && axis >= 0 && axis < 3) {
    CommitChange(tr("Equal Gaps"), WithEqualGaps(*scene(), selection_, static_cast<Axis>(axis)));
  }
}

void DocumentModel::PushSelection(const Vec3d& direction) {
  if (selection_.empty()) {
    return;
  }
  const Scene& scene = *arranged_scene();
  const auto distance = DistanceToPush(
      scene, selection_,
      {.direction = direction, .hidden = Hidden(scene), .ground_mm = PlaceOptions().ground_mm});
  if (!distance) {
    emit arranged(tr("Nothing is in the way there, so nothing was moved."), false);
  } else if (*distance == 0) {
    emit arranged(tr("It already touches something there."), false);
  } else {
    TransformSelection(Matrix4::Translation(direction * *distance), tr("Push Together"));
  }
}

void DocumentModel::arrangeOnPlates() {
  const PlateSettings& settings = UserSettings::Instance().settings().plates;
  PlatesFilled result =
      FillPlates(*scene(), selection_.empty() ? AllCopies(*scene()) : selection_,
                 {.margin_mm = settings.margin.mm, .gap_mm = settings.gap.mm}, settings.add_plates);
  constexpr std::size_t kMostNames = 5;
  QStringList names;
  for (const Object& object : result.scene.objects) {
    const auto count = static_cast<std::size_t>(std::ranges::count(
        result.left_out, object.id, [](const InstanceId& id) { return id.object; }));
    if (count > 0) {
      const QString name =
          object.name.empty() ? tr("Unnamed") : QString::fromStdString(object.name);
      names.append(count == 1 ? tr("“%1”").arg(name)
                              : tr("“%1” (%L2 copies)").arg(name).arg(count));
    }
  }
  if (std::cmp_greater(names.size(), kMostNames)) {
    const auto others = static_cast<std::size_t>(names.size()) - kMostNames;
    names.resize(kMostNames);
    names.append(tr("%L1 others").arg(others));
  }
  Commit(tr("Auto-Arrange"), std::move(result.scene));
  emit arranged(names.isEmpty()
                    ? QString()
                    : tr("There is no room on a plate for: %1").arg(names.join(tr(", "))),
                result.plates_added > 0);
}

bool DocumentModel::IsDesign() {
  return UserSettings::Instance().settings().view_mode == ViewMode::kDesign;
}

Vec3d DocumentModel::ZeroOf(std::size_t plate) const {
  return IsDesign() ? origin_ : scene()->PlateOrigin(plate);
}

Vec3d DocumentModel::ZeroNear(const Vec3d& point) const {
  return ZeroOf(NearestPlate(*scene(), point));
}

void DocumentModel::SetWorkPlane(const std::optional<Matrix4>& plane) {
  if (plane != options_.plane) {
    options_.plane = plane;
    UpdateSelectionBounds();
    emit originChanged();
    emit arrangeOptionsChanged();
  }
}

Matrix4 DocumentModel::ZeroFrameNear(const Vec3d& point) const {
  return options_.plane ? *options_.plane : Matrix4::Translation(ZeroNear(point));
}

FreePlaceOptions DocumentModel::PlaceOptions() const {
  return IsDesign() ? FreePlaceOptions{.stays_on_plate = false, .ground_mm = origin_.z}
                    : FreePlaceOptions{};
}

void DocumentModel::PlaceOrigin(const Vec3d& point) {
  placed_origin_ = point;
  UpdateOrigin();
}

void DocumentModel::resetOrigin() {
  placed_origin_.reset();
  UpdateOrigin();
}

void DocumentModel::UpdateOrigin() {
  const Bed& bed = scene()->bed;
  const bool is_middle = UserSettings::Instance().settings().ground.origin == GroundOrigin::kMiddle;
  const Vec3d usual = is_middle ? Vec3d{bed.width_mm / 2, bed.depth_mm / 2, 0} : Vec3d{};
  const Vec3d now = placed_origin_.value_or(usual);
  if (now != origin_ || IsDesign() != was_design_) {
    origin_ = now;
    was_design_ = IsDesign();
    emit originChanged();
    emit selectionBoundsChanged();
  }
}

bool DocumentModel::canAddPlate() const { return scene()->plates.size() < kMostPlates; }

void DocumentModel::addPlate() {
  if (auto added = WithPlateAdded(*scene())) {
    Commit(tr("Add Plate"), *std::move(added));
    emit arranged({}, true);
  }
}

void DocumentModel::removePlate(int plate) {
  if (plate < 0 || plate >= plateCount()) {
    return;
  }
  if (auto without = WithoutPlate(*scene(), static_cast<std::size_t>(plate))) {
    Commit(tr("Delete Plate"), *std::move(without));
  } else if (plateCount() > 1) {
    emit arranged(tr("Plate %1 wasn't deleted, because something on it is locked.").arg(plate + 1),
                  false);
  }
}

void DocumentModel::RenamePlate(std::size_t plate, const QString& name) {
  Scene renamed = *scene();
  if (plate < renamed.plates.size()) {
    renamed.plates[plate].name = name.trimmed().toStdString();
    Commit(tr("Rename Plate"), std::move(renamed));
  }
}

void DocumentModel::SelectPlate(std::size_t plate) {
  Selection selection;
  for (const Object& object : scene()->objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (object.instances[i].plate == plate) {
        selection.insert({object.id, i});
      }
    }
  }
  SetSelection(std::move(selection));
}

QList<double> DocumentModel::plateUsage() const {
  const std::vector<double>& usage = plate_checker_.result().usage;
  return {usage.begin(), usage.end()};
}

std::optional<Bed> DocumentModel::PrinterBed() const {
  return index_ && index_->has_settings ? std::optional(index_->scene.bed) : std::nullopt;
}

void DocumentModel::SetBed(const Bed& bed) {
  Commit(tr("Change Plate"), WithBed(*scene(), bed, !PrinterBed()));
}

void DocumentModel::moveSelectionToPlate(int plate) {
  if (plate < 0) {
    return;
  }
  if (auto moved = OnOtherPlate(*scene(), selection_, static_cast<std::size_t>(plate))) {
    Commit(tr("Move to Plate %1").arg(plate + 1), *std::move(moved));
  }
}

void DocumentModel::LayOnFace(const InstanceId& instance, const Vec3d& normal) {
  if (auto scene = LaidOnFace(*document_.scene(), instance, normal, PlaceOptions().ground_mm)) {
    SetSelection({instance});
    CommitChange(tr("Lay Face Down"), *std::move(scene));
  }
}

void DocumentModel::Apply(const QString& name, Scene scene, Selection selection) {
  document_.Commit(name.toStdString(), std::move(scene));
  SceneChanged();
  SetSelection(std::move(selection));
}

void DocumentModel::copySelection() {
  if (selection_.empty()) {
    return;
  }
  clipboard_->Set({arranged_scene(), selection_, selected_part_.has_value()});
}

void DocumentModel::cutSelection() {
  copySelection();
  RemoveSelection(tr("Cut"));
}

void DocumentModel::paste() {
  const CopiedObjects copied = clipboard_->objects();
  if (!copied.scene) {
    return;
  }
  if (!copied.is_part) {
    AddCopies(*copied.scene, copied.selection, tr("Paste"));
    return;
  }
  const auto source =
      std::ranges::find(copied.scene->objects, copied.selection.begin()->object, &Object::id);
  const Part& part = source->parts.front();
  if (canInsertHole()) {
    AddPart(part,
            copied.scene->WorldTransform(source->instances[copied.selection.begin()->index]) *
                part.transform,
            tr("Paste"));
    return;
  }
  // There is nothing to be a part of, so it becomes an object.
  Scene alone = *copied.scene;
  Object& object = alone.objects[static_cast<std::size_t>(source - copied.scene->objects.begin())];
  object.parts.front().role = PartRole::kNormal;
  object.parts.front().file_data = nullptr;  // It says that this is a hole.
  object.name = object.parts.front().name;
  object.file_data = nullptr;
  AddCopies(alone, copied.selection, tr("Paste"));
}

void DocumentModel::AddPart(const Part& part, const Matrix4& world, const QString& name) {
  const InstanceId copy = *selection_.begin();
  if (auto scene = WithPartAdded(*document_.scene(), copy, part, world)) {
    const std::size_t number =
        std::ranges::find(scene->objects, copy.object, &Object::id)->parts.size() - 1;
    CommitChange(name, *std::move(scene));
    SelectPart(copy, number);
  }
}

void DocumentModel::AddCopies(const Scene& source, const Selection& selection,
                              const QString& name) {
  Added result =
      WithCopies(*document_.scene(), source, selection, [this] { return document_.NewId(); });
  if (!result.added.empty()) {
    document_.Commit(name.toStdString(), std::move(result.scene));
    SceneChanged();
    SetSelection(std::move(result.added));
  }
}

void DocumentModel::duplicateSelection() {
  if (selected_part_) {
    const Object& object = *SelectedObject();
    const Part part = object.parts[*selected_part_];
    AddPart(part,
            scene()->WorldTransform(object.instances[selection_.begin()->index]) * part.transform,
            tr("Duplicate"));
    return;
  }
  AddCopies(*document_.scene(), selection_, tr("Duplicate"));
}

void DocumentModel::RemoveSelection(const QString& name) {
  if (selected_part_) {
    const InstanceId copy = *selection_.begin();
    CommitChange(name, WithoutPart(*document_.scene(), copy.object, *selected_part_));
  } else {
    CommitChange(name, Without(*document_.scene(), selection_));
  }
}

void DocumentModel::deleteSelection() { RemoveSelection(tr("Delete")); }

void DocumentModel::ToggleSelected(const InstanceId& instance) {
  Selection selection = selection_;
  if (selection.erase(instance) == 0) {
    selection.insert(instance);
  }
  SetSelection(std::move(selection));
}

void DocumentModel::selectAll() { SetSelection(AllCopies(*scene())); }

void DocumentModel::invertSelection() {
  Selection selection = AllCopies(*scene());
  std::erase_if(selection, [this](const InstanceId& id) { return selection_.contains(id); });
  SetSelection(std::move(selection));
}

void DocumentModel::clearSelection() { SetSelection({}); }

void DocumentModel::SceneChanged() {
  // If parts came or went, the numbers are about others.
  const Object* const object = SelectedObject();
  const bool had_part = selected_part_.has_value();
  if (object == nullptr || object->parts.size() != part_count_) {
    selected_part_.reset();
  }
  UsePart(selected_part_);
  checker_.Update(*scene());
  plate_checker_.Update(scene());
  if (isIsolated()) {
    isolated_out_ = SameCopies(*isolated_scene_, isolated_out_, *scene());
    isolated_scene_ = scene();
    if (isolated_out_.size() == AllCopies(*scene()).size()) {
      isolated_out_.clear();  // What was shown is gone.
    }
    if (!isIsolated()) {
      emit isolationChanged();
    }
  }
  UpdateOrigin();
  emit changed();
  // Takes out what no longer exists.
  Select(selection_, selected_part_);
  if (had_part && !selected_part_) {
    emit selectionChanged();
  }
  UpdateSelectionBounds();
  emit primitiveChanged();
  emit selectedShapesChanged();
}

bool DocumentModel::hasChanges() const {
  if (compared_ != std::array{scene(), saved_scene_}) {
    compared_ = {scene(), saved_scene_};
    if (scene()->objects.empty() && saved_scene_->objects.empty()) {
      are_same_ = true;  // There is nothing to save.
    } else if (PrinterBed()) {
      Scene with_saved_bed = *scene();
      with_saved_bed.bed = saved_scene_->bed;
      are_same_ = SameWhenSaved(with_saved_bed, *saved_scene_);
    } else {
      are_same_ = SameWhenSaved(*scene(), *saved_scene_);
    }
  }
  return is_unsaved_ || !are_same_;
}

void DocumentModel::groupSelection() {
  if (auto result =
          Grouped(*scene(), selection_order_, tr("Group").toStdString(), document_.NewId())) {
    Apply(tr("Group"), std::move(result->scene), std::move(result->changed));
  }
}

void DocumentModel::ungroupSelection() {
  if (auto result = Ungrouped(*scene(), selection_, [this] { return document_.NewId(); })) {
    Apply(tr("Ungroup"), std::move(result->scene), std::move(result->changed));
  }
}

bool DocumentModel::canUngroup() const {
  return std::ranges::any_of(scene()->objects, [this](const Object& object) {
    return IsGroup(object) &&
           std::ranges::find(selection_, object.id, &InstanceId::object) != selection_.end();
  });
}

void DocumentModel::separateSelection() {
  if (selection_.empty() || is_separating_) {
    return;
  }
  is_separating_ = true;
  using Pieces = std::shared_ptr<const PartPieces>;
  auto promise = std::make_shared<QPromise<Pieces>>();
  promise->future().then(
      this, [this, old_scene = scene(), selection = selection_](const Pieces& pieces) {
        is_separating_ = false;
        if (scene() != old_scene) {
          return;
        }
        std::size_t count = 0;
        for (const auto& [part, found] : *pieces) {
          count += found.size();
        }
        // Each is an object in the list, and drawn by itself.
        constexpr std::size_t kMostPieces = 2000;
        if (count > kMostPieces) {
          emit notSeparated(
              tr("There are %L1 pieces, which is too many. Nothing was changed.").arg(count));
          return;
        }
        auto result = Separated(*scene(), selection, *pieces, [this] { return document_.NewId(); });
        if (!result) {
          emit notSeparated(tr("Everything that is selected is in one piece."));
          return;
        }
        Apply(tr("Separate Pieces"), std::move(result->scene), std::move(result->changed));
      });
  promise->start();
  QThreadPool::globalInstance()->start([promise, scene = scene(), selection = selection_] {
    promise->addResult(std::make_shared<const PartPieces>(FindPieces(*scene, selection)));
    promise->finish();
  });
}

void DocumentModel::Commit(const QString& name, Scene scene) {
  if (scene != *document_.scene()) {
    document_.Commit(name.toStdString(), std::move(scene));
    SceneChanged();
  }
}

void DocumentModel::Rename(ObjectId object, std::optional<std::size_t> part, const QString& name) {
  if (const QString trimmed = name.trimmed(); !trimmed.isEmpty()) {
    Commit(tr("Rename"), Renamed(*scene(), object, part, trimmed.toStdString()));
  }
}

void DocumentModel::MoveInList(ObjectId object, ObjectId target) {
  Commit(tr("Change Order"), MovedInList(*scene(), object, target));
}

void DocumentModel::moveInList(int steps) {
  if (selection_.empty() || selection_.begin()->object != selection_.rbegin()->object) {
    return;
  }
  const std::vector<Object>& objects = scene()->objects;
  const InstanceId& first = *selection_.begin();
  const auto object = std::ranges::find(objects, first.object, &Object::id);
  const std::size_t plate = object->instances.at(first.index).plate;
  std::vector<ObjectId> on_plate;
  for (const Object& other : objects) {
    if (std::ranges::find(other.instances, plate, &Instance::plate) != other.instances.end()) {
      on_plate.push_back(other.id);
    }
  }
  const auto place = std::ranges::find(on_plate, first.object) - on_plate.begin();
  const auto target = std::clamp<std::ptrdiff_t>(place + steps, 0, std::ssize(on_plate) - 1);
  MoveInList(first.object, on_plate.at(static_cast<std::size_t>(target)));
}

void DocumentModel::SetHidden(const Selection& copies, bool is_hidden) {
  Commit(is_hidden ? tr("Hide") : tr("Show"), WithHidden(*scene(), copies, is_hidden));
}

void DocumentModel::SetLocked(const Selection& copies, bool is_locked) {
  Commit(is_locked ? tr("Lock") : tr("Unlock"), WithLocked(*scene(), copies, is_locked));
}

void DocumentModel::showAll() {
  EndIsolation();
  SetHidden(AllCopies(*scene()), false);
}

void DocumentModel::unlockAll() { SetLocked(AllCopies(*scene()), false); }

bool DocumentModel::hasHidden() const {
  return std::ranges::any_of(scene()->objects, [](const Object& object) {
    return std::ranges::any_of(object.instances, &Instance::is_hidden);
  });
}

bool DocumentModel::hasLocked() const {
  return std::ranges::any_of(scene()->objects, [](const Object& object) {
    return std::ranges::any_of(object.instances, &Instance::is_locked);
  });
}

void DocumentModel::isolateSelection() {
  if (isIsolated()) {
    EndIsolation();
    return;
  }
  if (selection_.empty()) {
    return;
  }
  isolated_scene_ = scene();
  isolated_out_ = AllCopies(*scene());
  for (const InstanceId& id : selection_) {
    isolated_out_.erase(id);
  }
  if (isIsolated()) {
    emit isolationChanged();
  }
}

void DocumentModel::EndIsolation() {
  if (isIsolated()) {
    isolated_out_.clear();
    isolated_scene_.reset();
    emit isolationChanged();
  }
}

Selection DocumentModel::Hidden(const Scene& scene) const {
  Selection result = isolated_out_;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (object.instances[i].is_hidden) {
        result.insert({object.id, i});
      }
    }
  }
  return result;
}

void DocumentModel::undo() {
  if (document_.Undo()) {
    SceneChanged();
  }
}

void DocumentModel::redo() {
  if (document_.Redo()) {
    SceneChanged();
  }
}

void DocumentModel::Add(Part part, const Vec3d& target) {
  Scene scene = *document_.scene();
  const Bounds& bounds = part.mesh->bounds();
  const Instance place = options_.plane ? PlaceOnPlane(scene, bounds, *options_.plane)
                                        : FreePlace(scene, bounds, target, PlaceOptions());
  const std::string name = part.name;
  const ObjectId id = document_.NewId();
  scene.objects.push_back({id, name, {std::move(part)}, {place}});
  //: The name of an undo step. %1 is what was added, such as "Box".
  document_.Commit(tr("Add %1").arg(QString::fromStdString(name)).toStdString(), std::move(scene));
  SceneChanged();
  SetSelection({{id, 0}});
}

void DocumentModel::AddPrimitive(PrimitiveShape shape, const Vec3d& target) {
  Part part;
  part.name = NameOf(shape).toStdString();
  part.primitive = DefaultPrimitive(shape);
  part.mesh = MakePrimitive(*part.primitive);
  Add(std::move(part), target);
}

void DocumentModel::InsertHole(PrimitiveShape shape) {
  if (!canInsertHole()) {
    return;
  }
  const InstanceId copy = *selection_.begin();
  const QString name = NameOf(shape);
  if (auto result = WithHole(*document_.scene(), copy, shape, name.toStdString(), options_.plane)) {
    //: The name of an undo step. %1 is a shape, such as "Box".
    CommitChange(tr("Add %1 as Hole").arg(name), std::move(result->scene));
    SelectPart(copy, result->part);
  }
}

bool DocumentModel::canInsertHole() const {
  const Object* const object = SelectedObject();
  return object != nullptr && CanEditParts(*object);
}

bool DocumentModel::hasHoles() const {
  return std::ranges::any_of(scene()->objects, [this](const Object& object) {
    return HasHoles(object) &&
           std::ranges::find(selection_, object.id, &InstanceId::object) != selection_.end();
  });
}

int DocumentModel::selectedPartRole() const {
  const Object* const object = SelectedObject();
  return object != nullptr && selected_part_ && *selected_part_ < object->parts.size()
             ? static_cast<int>(object->parts[*selected_part_].role)
             : -1;
}

std::optional<DocumentModel::SelectedSolid> DocumentModel::FindSelectedSolid() const {
  const Object* const object = SelectedObject();
  if (object == nullptr || (object->parts.size() != 1 && !selected_part_)) {
    return std::nullopt;
  }
  const InstanceId& first = *selection_.begin();
  const std::size_t number = selected_part_.value_or(0);
  // Changing one copy changes all.
  if (first.index >= object->instances.size() || number >= object->parts.size() ||
      !CanEditParts(*object)) {
    return std::nullopt;
  }
  const Part& part = object->parts[number];
  const Matrix4 transform = object->instances[first.index].transform * part.transform;
  return SelectedSolid{
      first.object,
      number,
      &part,
      {Length(transform.TransformVector({1, 0, 0})), Length(transform.TransformVector({0, 1, 0})),
       Length(transform.TransformVector({0, 0, 1}))}};
}

std::optional<DocumentModel::SelectedPrimitive> DocumentModel::FindSelectedPrimitive() const {
  const auto selected = FindSelectedSolid();
  if (!selected || !selected->solid->primitive) {
    return std::nullopt;
  }
  return SelectedPrimitive{selected->object, selected->part, *selected->solid->primitive,
                           selected->scale};
}

std::optional<DocumentModel::SelectedText> DocumentModel::FindSelectedText() const {
  const auto selected = FindSelectedSolid();
  if (!selected || !selected->solid->text) {
    return std::nullopt;
  }
  return SelectedText{selected->object, selected->part, selected->solid->text, selected->scale};
}

std::optional<DocumentModel::SelectedOutline> DocumentModel::FindSelectedOutline() const {
  const auto selected = FindSelectedSolid();
  if (!selected || !selected->solid->outline) {
    return std::nullopt;
  }
  const InstanceId copy = *selection_.begin();
  return SelectedOutline{.copy = copy,
                         .part = selected->part,
                         .outline = selected->solid->outline,
                         .world = scene()->WorldTransform(SelectedObject()->instances[copy.index]) *
                                  selected->solid->transform,
                         .is_cut = selected->solid->role == PartRole::kNegative};
}

TextShape DocumentModel::NewText(TextUse use) const {
  TextShape text = last_text_;
  text.use = use;
  if (use == TextUse::kRaised || use == TextUse::kCut) {
    text.depth_mm = last_face_depth_mm_;
  }
  if (!TextFonts().contains(QString::fromStdString(text.font))) {
    text.font = UsualTextFont().toStdString();
  }
  //: What new text says until the user types something.
  text.text = tr("Text").toStdString();
  if (!MakeOutlines(text).isEmpty()) {
    qCWarning(lcDocument) << "a font has no letters";
  }
  return text;
}

void DocumentModel::AddText(const Vec3d& target) {
  const TextShape text = NewText(TextUse::kLying);
  Part part;
  part.name = NameOf(text);
  part.mesh = MakeText(text);
  part.text = std::make_shared<const TextShape>(text);
  if (part.mesh) {
    Add(std::move(part), target);
    emit textAdded();
  }
}

void DocumentModel::AddTextToFace(const InstanceId& copy, const Matrix4& face, bool cuts) {
  const TextShape text = NewText(cuts ? TextUse::kCut : TextUse::kRaised);
  Part part;
  part.name = NameOf(text);
  part.role = cuts ? PartRole::kNegative : PartRole::kNormal;
  part.mesh = MakeText(text);
  part.text = std::make_shared<const TextShape>(text);
  if (!part.mesh) {
    return;
  }
  if (auto scene = WithPartAdded(*document_.scene(), copy, std::move(part), face)) {
    const std::size_t number =
        std::ranges::find(scene->objects, copy.object, &Object::id)->parts.size() - 1;
    Commit(tr("Add Text"), *std::move(scene));
    SelectPart(copy, number);
    emit textAdded();
  }
}

bool DocumentModel::ChangeText(TextShape text, bool is_typing) {
  text = Corrected(std::move(text));
  const auto selected = FindSelectedText();
  if (!selected || text == *selected->text) {
    return true;
  }
  const MeshPtr mesh = IsValid(text) ? MakeText(text) : nullptr;
  if (!mesh) {
    return false;
  }
  Scene scene = *document_.scene();
  Object& object = *std::ranges::find(scene.objects, selected->object, &Object::id);
  Part& part = object.parts[selected->part];
  if (text.align != selected->text->align) {
    // Only the lines move against each other, and not the whole text.
    part.transform =
        part.transform *
        Matrix4::Translation({part.mesh->bounds().center().x - mesh->bounds().center().x, 0, 0});
  }
  if (text.use != selected->text->use && part.role != PartRole::kModifier) {
    part.role = text.use == TextUse::kCut ? PartRole::kNegative : PartRole::kNormal;
  }
  // Names follow the text until the user chooses another.
  const std::string old_name = NameOf(*selected->text);
  for (std::string* const name : {&part.name, &object.name}) {
    if (*name == old_name && (name == &part.name || object.parts.size() == 1)) {
      *name = NameOf(text);
    }
  }
  const bool is_on_face = text.use == TextUse::kRaised || text.use == TextUse::kCut;
  double& depth = is_on_face ? last_face_depth_mm_ : last_text_.depth_mm;
  const double other_depth = last_text_.depth_mm;
  last_text_ = text;
  last_text_.depth_mm = other_depth;
  depth = text.depth_mm;
  last_text_.glyphs.clear();
  last_text_.lines.clear();
  part.mesh = mesh;
  part.surface = nullptr;
  part.text = std::make_shared<const TextShape>(std::move(text));
  if (is_typing && typed_scene_ && typed_scene_ == document_.scene()) {
    document_.Amend(WithPlatesUnder(std::move(scene), selection_));
    typed_scene_ = document_.scene();
    SceneChanged();
    return true;
  }
  CommitChange(tr("Change Text"), std::move(scene));
  typed_scene_ = is_typing ? document_.scene() : nullptr;
  return true;
}

int DocumentModel::primitiveShape() const {
  const auto selected = FindSelectedPrimitive();
  return selected ? static_cast<int>(selected->primitive.shape) : -1;
}

QList<double> DocumentModel::primitiveSize() const {
  const auto selected = FindSelectedPrimitive();
  if (!selected) {
    return {};
  }
  const Vec3d& size = selected->primitive.size;
  const Vec3d& scale = selected->scale;
  return {size.x * scale.x, size.y * scale.y, size.z * scale.z};
}

double DocumentModel::primitiveWall() const {
  const auto selected = FindSelectedPrimitive();
  return selected ? selected->primitive.wall * selected->scale.x : 0;
}

int DocumentModel::primitiveSides() const {
  const auto selected = FindSelectedPrimitive();
  return selected ? selected->primitive.sides : 0;
}

void DocumentModel::setPrimitiveSize(int axis, double millimeters) {
  auto selected = FindSelectedPrimitive();
  if (!selected || axis < 0 || axis > 2) {
    return;
  }
  Vec3d& size = selected->primitive.size;
  if (axis == 0) {
    size.x = millimeters / selected->scale.x;
  } else if (axis == 1) {
    size.y = millimeters / selected->scale.y;
  } else {
    size.z = millimeters / selected->scale.z;
  }
  ChangePrimitive(selected->primitive);
}

void DocumentModel::setPrimitiveWall(double millimeters) {
  if (auto selected = FindSelectedPrimitive()) {
    selected->primitive.wall = millimeters / selected->scale.x;
    ChangePrimitive(selected->primitive);
  }
}

void DocumentModel::setPrimitiveSides(int sides) {
  if (auto selected = FindSelectedPrimitive()) {
    selected->primitive.sides = sides;
    ChangePrimitive(selected->primitive);
  }
}

void DocumentModel::ChangePrimitive(const Primitive& primitive) {
  const Primitive corrected = Corrected(primitive);
  const auto selected = FindSelectedPrimitive();
  if (!selected || corrected == selected->primitive || !IsValid(corrected)) {
    return;
  }
  Scene scene = *document_.scene();
  Part& part =
      std::ranges::find(scene.objects, selected->object, &Object::id)->parts[selected->part];
  part.primitive = corrected;
  const MeshPtr old = std::exchange(part.mesh, MakePrimitive(corrected));
  if (!std::ranges::equal(old->triangles(), part.mesh->triangles())) {
    part.surface = nullptr;  // The colors of faces belong to other triangles.
  }
  //: The name of an undo step. %1 is a shape, such as "Box".
  CommitChange(tr("Change %1").arg(NameOf(corrected.shape)), std::move(scene));
}

}  // namespace mulciber
