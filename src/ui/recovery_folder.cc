#include "recovery_folder.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <array>
#include <system_error>
#include <utility>

namespace mulciber {
namespace {

namespace fs = std::filesystem;

constexpr const char* kRecord = "copy.json";
constexpr const char* kLock = "lock";
// One for the present copy, one for the next, and one that the document may still need.
constexpr std::array kFiles = {"1.3mf", "2.3mf", "3.3mf"};

QString ToQString(const fs::path& path) {
  return QString::fromStdU16String(path.generic_u16string());
}

fs::path ToPath(const QJsonValue& value) { return {value.toString().toStdU16String()}; }

}  // namespace

RecoveryFolder::RecoveryFolder(fs::path folder)
    : folder_(std::move(folder)), lock_(std::make_unique<QLockFile>(ToQString(folder_ / kLock))) {
  // A lock doesn't get old, however long the app runs. It is free if that process is gone.
  lock_->setStaleLockTime(0);
}

std::unique_ptr<RecoveryFolder> RecoveryFolder::Create(const fs::path& root) {
  const fs::path folder =
      root / QUuid::createUuid().toString(QUuid::WithoutBraces).toStdU16String();
  std::error_code error;
  fs::create_directories(folder, error);
  if (error) {
    return nullptr;
  }
  std::unique_ptr<RecoveryFolder> result(new RecoveryFolder(folder));
  return result->lock_->tryLock(0) ? std::move(result) : nullptr;
}

std::vector<std::unique_ptr<RecoveryFolder>> RecoveryFolder::FindLeft(const fs::path& root) {
  std::vector<std::unique_ptr<RecoveryFolder>> result;
  std::error_code error;
  std::vector<fs::path> folders;
  for (fs::directory_iterator entry(root, error), end; !error && entry != end;
       entry.increment(error)) {
    std::error_code ignored;
    // Only names that Create() makes.
    if (entry->is_directory(ignored) &&
        !QUuid::fromString(ToQString(entry->path().filename())).isNull()) {
      folders.push_back(entry->path());
    }
  }
  for (const fs::path& path : folders) {
    std::unique_ptr<RecoveryFolder> folder(new RecoveryFolder(path));
    if (!folder->lock_->tryLock(0)) {
      continue;  // In use.
    }
    if (folder->ReadRecord()) {
      result.push_back(std::move(folder));
    } else {
      folder->Remove();
    }
  }
  std::ranges::sort(result, std::ranges::greater(),
                    [](const auto& folder) { return folder->TimeOfCopy(); });
  return result;
}

fs::path RecoveryFolder::NextFile(const fs::path& used) const {
  for (const char* const name : kFiles) {
    const fs::path file = folder_ / name;
    if (file != copy_ && file != used) {
      return file;
    }
  }
  return {};  // Can't happen, since there are three.
}

bool RecoveryFolder::SetCopy(const fs::path& file, const RecoverySource& source,
                             const fs::path& used) {
  QJsonObject record{{"version", 1},
                     {"file", ToQString(file.filename())},
                     {"path", ToQString(source.path)},
                     {"importedFrom", ToQString(source.source_path)}};
  if (source.stamp) {
    // As text, since JSON numbers aren't exact enough. Only read on this computer.
    record["size"] = QString::number(source.stamp->size);
    record["changed"] =
        QString::number(static_cast<qint64>(source.stamp->changed.time_since_epoch().count()));
  }
  QSaveFile out(ToQString(folder_ / kRecord));
  const QByteArray text = QJsonDocument(record).toJson();
  if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size() || !out.commit()) {
    return false;
  }
  const fs::path old = std::exchange(copy_, file);
  source_ = source;
  if (!old.empty() && old != file && old != used) {
    std::error_code ignored;
    fs::remove(old, ignored);
  }
  return true;
}

bool RecoveryFolder::ReadRecord() {
  QFile in(ToQString(folder_ / kRecord));
  if (!in.open(QIODevice::ReadOnly)) {
    return false;
  }
  constexpr qint64 kMaxBytes = 1 << 20;
  const QJsonObject record = QJsonDocument::fromJson(in.read(kMaxBytes)).object();
  const QString file = record["file"].toString();
  const auto known = std::ranges::find_if(
      kFiles, [&file](const char* name) { return file == QLatin1String(name); });
  std::error_code error;
  if (known == kFiles.end() || !fs::is_regular_file(folder_ / *known, error)) {
    return false;
  }
  copy_ = folder_ / *known;
  source_.path = ToPath(record["path"]);
  source_.source_path = ToPath(record["importedFrom"]);
  if (record.contains("size")) {
    using Time = fs::file_time_type;
    source_.stamp = FileStamp{
        static_cast<std::uintmax_t>(record["size"].toString().toULongLong()),
        Time(Time::duration(static_cast<Time::rep>(record["changed"].toString().toLongLong())))};
  }
  return true;
}

void RecoveryFolder::RemoveFiles(const fs::path& except) {
  std::error_code ignored;
  // First, so that nothing incomplete can count as a copy.
  fs::remove(folder_ / kRecord, ignored);
  for (const char* const name : kFiles) {
    if (const fs::path file = folder_ / name; file != except) {
      fs::remove(file, ignored);
    }
  }
}

void RecoveryFolder::Clear(const fs::path& used) {
  if (!copy_.empty()) {
    copy_.clear();
    RemoveFiles(used);
  }
}

void RecoveryFolder::Remove() {
  RemoveFiles({});
  copy_.clear();
  std::error_code ignored;
  // Left by a crash while writing.
  for (const char* const name : kFiles) {
    fs::path file = folder_ / name;
    fs::remove(file += ".tmp", ignored);
  }
  lock_->unlock();
  // Only if it is empty: there may be something that isn't ours.
  fs::remove(folder_, ignored);
}

QDateTime RecoveryFolder::TimeOfCopy() const { return QFileInfo(ToQString(copy_)).lastModified(); }

QString RecoveryFolder::name() const { return ToQString(folder_.filename()); }

}  // namespace mulciber
