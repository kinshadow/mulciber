#include "document_model.h"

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

QString NoticeFor(const LoadedProject& project) {
  return project.is_from_newer_version
             ? DocumentModel::tr(
                   "This project is from a newer Bambu Studio than Mulciber was "
                   "tested with. Something may look wrong or be missing.")
             : QString();
}

}  // namespace

DocumentModel::DocumentModel(QObject* parent) : QObject(parent) {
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

  auto promise = std::make_shared<QPromise<Result>>();
  promise->future().then(
      this, [this, progress = progress_, name = loading_name_](QFuture<Result> future) {
        // Another file may have been chosen since.
        if (progress == progress_) {
          FinishOpening(name, future.takeResult());
        }
      });
  promise->start();
  QThreadPool::globalInstance()->start(
      [promise, progress = progress_, path = info.filesystemAbsoluteFilePath()] {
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

void DocumentModel::FinishOpening(const QString& name,
                                  std::variant<LoadedProject, LoadError> result) {
  progress_.reset();
  progress_timer_.stop();
  loading_name_.clear();
  emit loadingNameChanged();
  if (const auto* error = std::get_if<LoadError>(&result)) {
    emit openFailed(Describe(*error, name));
    return;
  }
  auto& project = std::get<LoadedProject>(result);
  const QString notice = NoticeFor(project);
  document_.Reset(std::move(project.scene));
  file_name_ = name;
  SceneChanged();
  emit opened(notice);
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
