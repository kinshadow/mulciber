#include "exporter.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFuture>
#include <QLoggingCategory>
#include <QPromise>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUuid>
#include <algorithm>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "background.h"
#include "plugins/slicer_file.h"

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcExport, "mulciber.export")

QString ToQString(const std::filesystem::path& path) {
  return QString::fromStdU16String(path.generic_u16string());
}

// Every format that can be written, in the order of the plugins.
std::vector<const PluginInfo::Format*> FormatsOf(const PluginList& plugins) {
  std::vector<const PluginInfo::Format*> result;
  for (const PluginInfo& plugin : plugins.plugins()) {
    for (const PluginInfo::Format& format : plugin.formats) {
      // Not those of a plugin that another one is preferred to.
      if (plugin.exports && !format.extensions.empty() &&
          plugins.Writers(format.extensions.front()).front() == &plugin) {
        result.push_back(&format);
      }
    }
  }
  return result;
}

// Without characters that a system doesn't allow in names of files.
QString AsFileName(QString name) {
  for (QChar& c : name) {
    if (c < ' ' || QStringLiteral("<>:\"/\\|?*").contains(c)) {
      c = '_';
    }
  }
  return name.trimmed();
}

// An empty folder for one file, or nothing if it can't be made. The slicer may read the file again
// later, so nothing says when it can go. Those of a week ago are removed here.
QString FolderForSlicer() {
  constexpr int kDaysToKeep = 7;
  const QDir all(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/for slicer");
  const QDateTime oldest = QDateTime::currentDateTimeUtc().addDays(-kDaysToKeep);
  for (const QFileInfo& folder : all.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    // Only what was made here.
    if (!folder.isSymLink() && !QUuid::fromString(folder.fileName()).isNull() &&
        folder.lastModified() < oldest) {
      QDir(folder.filePath()).removeRecursively();
    }
  }
  const QString name = all.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
  return QDir().mkpath(name) ? name : QString();
}

QString Describe(const SlicerFileReport& report) {
  QStringList result;
  if (!report.uncut.empty()) {
    QStringList names;
    for (const std::string& name : report.uncut) {
      names.append(QString::fromStdString(name));
    }
    result.append(
        Exporter::tr("The holes of %1 couldn't be cut, so they are missing there. Repair it first.")
            .arg(names.join(", ")));
  }
  if (report.left_out_parts) {
    result.append(Exporter::tr("Modifiers and other parts that aren't printed are missing there."));
  }
  return result.join(' ');
}

QString Describe(const ExportError& error, const QString& name) {
  using Kind = ExportError::Kind;
  const QString detail = QString::fromStdString(error.detail);
  switch (error.kind) {
    case Kind::kUnknownFormat:
      return Exporter::tr(
                 "Mulciber can't export to the format of “%1”. Choose one from the list. For 3MF, "
                 "use Save As.")
          .arg(name);
    case Kind::kNothingToExport:
      return Exporter::tr("There are no objects to export.");
    case Kind::kCannotWrite:
      return Exporter::tr(
                 "“%1” can't be written. Check that the disk has space, that you may change the "
                 "file, and that no other program has it open.")
          .arg(name);
    case Kind::kOutOfMemory:
      return Exporter::tr(
                 "There isn't enough memory to export “%1”. Close other programs, or export fewer "
                 "objects at once.")
          .arg(name);
    case Kind::kNoWorker:
      return Exporter::tr(
          "A part of Mulciber is missing or can't be started. Install Mulciber again.");
    case Kind::kBadPlugin:
      return Exporter::tr("The plugin “%1” doesn't work with this version of Mulciber.")
          .arg(detail);
    case Kind::kPluginCrashed:
      return Exporter::tr("The plugin “%1” stopped while it wrote “%2”. Nothing was changed.")
          .arg(detail, name);
    case Kind::kFailed:
      return detail.isEmpty() ? Exporter::tr("“%1” wasn't exported.").arg(name)
                              : Exporter::tr("“%1” wasn't exported. %2").arg(name, detail);
    case Kind::kCanceled:
      break;
  }
  return {};
}

}  // namespace

Exporter::Exporter(QObject* parent) : QObject(parent) {
  constexpr int kProgressIntervalMs = 100;
  progress_timer_.setInterval(kProgressIntervalMs);
  connect(&progress_timer_, &QTimer::timeout, this, &Exporter::progressChanged);
  connect(&Plugins::Instance(), &Plugins::changed, this, &Exporter::nameFiltersChanged);
  connect(this, &Exporter::documentChanged, this, &Exporter::nameFiltersChanged);
}

Exporter::~Exporter() {
  // The thread doesn't use this object, but should stop soon.
  if (progress_) {
    progress_->canceled = true;
  }
}

double Exporter::progress() const { return progress_ ? progress_->fraction.load() : 0; }

QStringList Exporter::nameFilters() const {
  QStringList result;
  if (document_ != nullptr) {
    for (const PluginInfo::Format* const format : FormatsOf(document_->plugins())) {
      QStringList patterns;
      for (const std::string& extension : format->extensions) {
        patterns.append("*." + QString::fromStdString(extension));
      }
      result.append(
          tr("%1 files (%2)").arg(QString::fromStdString(format->name), patterns.join(' ')));
    }
  }
  return result;
}

int Exporter::lastFilter() const {
  const auto formats = FormatsOf(document_->plugins());
  const auto found = std::ranges::find_if(formats, [this](const PluginInfo::Format* format) {
    return std::ranges::find(format->extensions, last_extension_) != format->extensions.end();
  });
  return found != formats.end() ? static_cast<int>(found - formats.begin()) : 0;
}

QUrl Exporter::suggestedUrl(bool selection_only) const {
  const QFileInfo document(document_->suggestedUrl().toLocalFile());
  QString name = document.completeBaseName();
  const Selection& selection = document_->selection();
  if (selection_only && selection.size() == 1) {
    for (const Object& object : document_->scene()->objects) {
      if (object.id == selection.begin()->object) {
        name = AsFileName(QString::fromStdString(object.name));
      }
    }
  }
  if (name.isEmpty()) {
    name = tr("Untitled");
  }
  name += "." + QString::fromStdString(last_extension_);
  // Without a folder, the dialog starts where it was last.
  return document.filePath().isEmpty() ? QUrl()
                                       : QUrl::fromLocalFile(document.absolutePath() + "/" + name);
}

void Exporter::exportTo(const QUrl& file, bool selection_only) {
  if (progress_ || document_ == nullptr) {
    return;
  }
  if (!file.isLocalFile()) {
    emit failed(tr("Files can only be exported to this computer."));
    return;
  }
  Request request{document_->scene(), selection_only ? document_->selection() : Selection(),
                  QFileInfo(file.toLocalFile()).filesystemAbsoluteFilePath()};
  if (selection_only && request.selection.empty()) {
    emit failed(Describe({ExportError::Kind::kNothingToExport, {}}, {}));
    return;
  }
  if (HasColors(*request.scene, request.selection)) {
    for (const std::filesystem::path& other : CompanionsOf(document_->plugins(), request.path)) {
      std::error_code error;
      if (std::filesystem::exists(other, error)) {
        unanswered_ = std::move(request);
        emit replaceQuestion(ToQString(other.filename()));
        return;
      }
    }
  }
  Start(request);
}

void Exporter::continueExport(bool replace) {
  const auto request = std::exchange(unanswered_, std::nullopt);
  if (request && replace && !progress_) {
    Start(*request);
  }
}

void Exporter::cancel() {
  if (progress_) {
    progress_->canceled = true;
  }
}

void Exporter::exportForSlicer(bool as_stl) {
  if (progress_ || document_ == nullptr) {
    return;
  }
  QString name = AsFileName(QFileInfo(document_->fileName()).completeBaseName());
  if (name.isEmpty()) {
    name = tr("Untitled");
  }
  const QString folder = FolderForSlicer();
  if (folder.isEmpty()) {
    emit failed(Describe({ExportError::Kind::kCannotWrite, {}}, name));
    return;
  }
  const QString file = folder + "/" + name + (as_stl ? ".stl" : ".3mf");
  const std::filesystem::path path = QFileInfo(file).filesystemFilePath();
  Begin(path);
  using SlicerResult = std::variant<SlicerFileReport, ExportError>;
  RunInBackground<SlicerResult>(
      this,
      [path, scene = document_->scene(), progress = progress_,
       plugins = document_->shared_plugins(),
       version = QCoreApplication::applicationVersion().toStdString()] {
        return WriteForSlicer(*plugins, *scene, path, version, *progress);
      },
      [this, file](const SlicerResult& result) {
        End();
        const auto* const error = std::get_if<ExportError>(&result);
        qCInfo(lcExport) << "wrote a file for the slicer, error"
                         << (error != nullptr ? static_cast<int>(error->kind) : -1);
        if (error == nullptr) {
          emit exportedForSlicer(QUrl::fromLocalFile(file),
                                 Describe(std::get<SlicerFileReport>(result)));
        } else if (error->kind != ExportError::Kind::kCanceled) {
          emit failed(Describe(*error, QFileInfo(file).fileName()));
        }
      });
}

void Exporter::Begin(const std::filesystem::path& path) {
  progress_ = std::make_shared<LoadProgress>();
  file_name_ = ToQString(path.filename());
  progress_timer_.start();
  emit fileNameChanged();
  emit progressChanged();
}

void Exporter::End() {
  progress_.reset();
  progress_timer_.stop();
  file_name_.clear();
  emit fileNameChanged();
}

void Exporter::Start(const Request& request) {
  Begin(request.path);
  auto promise = std::make_shared<QPromise<Result>>();
  promise->future().then(
      this, [this, path = request.path](const Result& result) { Finish(path, result); });
  promise->start();
  QThreadPool::globalInstance()->start(
      [promise, request, progress = progress_, plugins = document_->shared_plugins()] {
        promise->addResult(
            ExportFile(*plugins, *request.scene, request.selection, request.path, *progress));
        promise->finish();
      });
}

void Exporter::Finish(const std::filesystem::path& path, const Result& result) {
  End();
  const QString name = ToQString(path.filename());
  const auto* const error = std::get_if<ExportError>(&result);
  qCInfo(lcExport) << "exported, error" << (error != nullptr ? static_cast<int>(error->kind) : -1);
  if (error != nullptr) {
    if (error->kind != ExportError::Kind::kCanceled) {
      emit failed(Describe(*error, name));
    }
    return;
  }
  last_extension_ = QFileInfo(name).suffix().toLower().toStdString();
  const auto& report = std::get<ExportReport>(result);
  QStringList notice = {tr("“%1” was exported.").arg(name)};
  if (report.left_out_parts) {
    notice.append(
        tr("Holes that the slicer would cut, and other parts that aren't printed, were left out."));
  }
  if (report.has_approximate_paint) {
    notice.append(tr("Painting that is finer than the triangles became coarser."));
  }
  for (const std::string& warning : report.warnings) {
    notice.append(QString::fromStdString(warning));
  }
  emit exported(notice.join(' '));
}

}  // namespace mulciber
