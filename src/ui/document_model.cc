#include "document_model.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QFuture>
#include <QPromise>
#include <QThreadPool>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

QString ToQString(const std::optional<std::string_view>& text) {
  return text ? QString::fromUtf8(text->data(), static_cast<qsizetype>(text->size())) : QString();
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
                 "“%1” is not a 3MF file, or is damaged. Other formats can't be "
                 "opened yet.")
          .arg(name);
    case Kind::kNoModel:
      return DocumentModel::tr("“%1” holds no 3D model.").arg(name);
    case Kind::kNothingToShow:
      return DocumentModel::tr(
                 "“%1” holds no objects. If it was saved as a sliced file, open the "
                 "project that it was made from.")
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

QString NoticeFor(const LoadedProject& project) {
  return project.is_from_newer_version
             ? DocumentModel::tr(
                   "This project is from a newer Bambu Studio than Mulciber was "
                   "tested with. Something may look wrong or be missing.")
             : QString();
}

}  // namespace

DocumentModel::DocumentModel(QObject* parent) : QObject(parent), saved_scene_(scene()) {
  constexpr int kProgressIntervalMs = 100;
  progress_timer_.setInterval(kProgressIntervalMs);
  connect(&progress_timer_, &QTimer::timeout, this, &DocumentModel::loadingProgressChanged);
  connect(&checker_, &MeshChecker::checked, this, &DocumentModel::meshesChecked);
}

DocumentModel::~DocumentModel() {
  // The thread that loads doesn't use this object, but should stop soon.
  if (progress_) {
    progress_->canceled = true;
  }
}

double DocumentModel::loadingProgress() const { return progress_ ? progress_->fraction.load() : 0; }

void DocumentModel::open(const QUrl& file) {
  using Result = std::variant<LoadedProject, LoadError>;

  if (!saving_name_.isEmpty()) {
    return;
  }
  cancelOpening();
  const QFileInfo info(file.toLocalFile());
  if (!file.isLocalFile()) {
    emit openFailed(tr("Only files on this computer can be opened."));
    return;
  }
  progress_ = std::make_shared<LoadProgress>();
  loading_name_ = info.fileName();
  progress_timer_.start();
  emit loadingNameChanged();

  const std::filesystem::path path = info.filesystemAbsoluteFilePath();
  auto promise = std::make_shared<QPromise<Result>>();
  promise->future().then(this, [this, progress = progress_, path](QFuture<Result> future) {
    // Another file may have been chosen since.
    if (progress == progress_) {
      FinishOpening(path, future.takeResult());
    }
  });
  promise->start();
  QThreadPool::globalInstance()->start([promise, progress = progress_, path] {
    promise->addResult(LoadProject(path, *progress));
    promise->finish();
  });
}

void DocumentModel::cancelOpening() {
  if (!progress_) {
    return;
  }
  progress_->canceled = true;
  progress_.reset();
  progress_timer_.stop();
  loading_name_.clear();
  emit loadingNameChanged();
}

void DocumentModel::FinishOpening(const std::filesystem::path& path,
                                  std::variant<LoadedProject, LoadError> result) {
  progress_.reset();
  progress_timer_.stop();
  loading_name_.clear();
  emit loadingNameChanged();
  if (const auto* error = std::get_if<LoadError>(&result)) {
    emit openFailed(Describe(*error, ToQString(path.filename())));
    return;
  }
  auto& project = std::get<LoadedProject>(result);
  const QString notice = NoticeFor(project);
  document_.Reset(std::move(project.scene));
  path_ = path;
  stamp_ = project.stamp;
  saved_scene_ = scene();
  can_rewrite_ = project.is_own_project;
  SceneChanged();
  emit opened(notice);
}

QString DocumentModel::fileName() const { return ToQString(path_.filename()); }

QUrl DocumentModel::fileUrl() const {
  return path_.empty() ? QUrl() : QUrl::fromLocalFile(ToQString(path_));
}

void DocumentModel::clear() {
  if (!saving_name_.isEmpty()) {
    return;
  }
  cancelOpening();
  document_.Reset({});
  path_.clear();
  stamp_.reset();
  saved_scene_ = scene();
  can_rewrite_ = true;
  SceneChanged();
}

void DocumentModel::save() {
  if (path_.empty() || !saving_name_.isEmpty()) {
    return;
  }
  if (FileStamp::Of(path_) != stamp_) {
    emit saveFailed(Describe(SaveError::kOriginalChanged, fileName()));
  } else if (hasChanges()) {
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
  if (!canSave()) {
    emit saveFailed(
        tr("“%1” was made by another program and has changes. Mulciber can only save exact copies "
           "of such files so far. Undo the changes to save it.")
            .arg(fileName()));
    return;
  }
  saving_name_ = ToQString(path.filename());
  emit savingNameChanged();

  auto promise = std::make_shared<QPromise<SaveResult>>();
  promise->future().then(this, [this, path, scene = scene()](const SaveResult& result) {
    FinishSaving(path, scene, result);
  });
  promise->start();
  QThreadPool::globalInstance()->start(
      [promise, path, scene = scene(), rewrite = can_rewrite_, original = path_,
       stamp = stamp_.value_or(FileStamp{}),
       version = QCoreApplication::applicationVersion().toStdString()] {
        const auto error =
            rewrite ? WriteProject(*scene, path, version) : CopyProject(original, stamp, path);
        promise->addResult(SaveResult{error, FileStamp::Of(path)});
        promise->finish();
      });
}

void DocumentModel::FinishSaving(const std::filesystem::path& path, const ScenePtr& scene,
                                 const SaveResult& result) {
  const QString name = std::exchange(saving_name_, {});
  emit savingNameChanged();
  if (result.error) {
    // What can't be written is the new file, but what may have changed is the original.
    emit saveFailed(
        Describe(*result.error, *result.error == SaveError::kOriginalChanged ? fileName() : name));
    return;
  }
  path_ = path;
  stamp_ = result.stamp;
  saved_scene_ = scene;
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

void DocumentModel::addBox() { Add(tr("Box"), MakeBox({20, 20, 20})); }

void DocumentModel::addTestSphere(int triangles) {
  // MakeSphere gives 2 * segments * (rings - 1) triangles. Twice as many segments as rings makes
  // them roughly square.
  const auto rings =
      std::max<std::size_t>(3, static_cast<std::size_t>(std::lround(std::sqrt(triangles / 4.0))));
  Add(tr("Test Sphere"), MakeSphere(80, rings * 2, rings + 1));
}

void DocumentModel::SetSelection(Selection selection) {
  std::erase_if(selection, [this](const InstanceId& id) {
    const auto object = std::ranges::find(scene()->objects, id.object, &Object::id);
    return object == scene()->objects.end() || id.index >= object->instances.size();
  });
  if (selection != selection_) {
    selection_ = std::move(selection);
    emit selectionChanged();
  }
}

void DocumentModel::ToggleSelected(const InstanceId& instance) {
  Selection selection = selection_;
  if (selection.erase(instance) == 0) {
    selection.insert(instance);
  }
  SetSelection(std::move(selection));
}

void DocumentModel::selectAll() {
  Selection all;
  for (const Object& object : scene()->objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      all.insert({object.id, i});
    }
  }
  SetSelection(std::move(all));
}

void DocumentModel::clearSelection() { SetSelection({}); }

void DocumentModel::SceneChanged() {
  checker_.Update(*scene());
  emit changed();
  // Takes out what no longer exists.
  SetSelection(selection_);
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

void DocumentModel::Add(const QString& name, MeshPtr mesh) {
  constexpr double kGapMm = 5;
  Scene scene = *document_.scene();
  Vec3d position{scene.plate_width_mm / 2, scene.plate_depth_mm / 2, 0};
  if (const auto bounds = scene.WorldBounds()) {
    position.x = bounds->maximum.x + kGapMm - mesh->bounds().minimum.x;
  }
  const std::string object_name = name.toStdString();
  Part part;
  part.name = object_name;
  part.mesh = std::move(mesh);
  const ObjectId id = document_.NewId();
  scene.objects.push_back({id,
                           object_name,
                           {std::move(part)},
                           {{.plate = 0, .transform = Matrix4::Translation(position)}}});
  //: The name of an undo step. %1 is what was added, such as "Box".
  document_.Commit(tr("Add %1").arg(name).toStdString(), std::move(scene));
  SceneChanged();
  SetSelection({{id, 0}});
}

}  // namespace mulciber
