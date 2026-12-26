#ifndef MULCIBER_UI_RECOVERY_FOLDER_H_
#define MULCIBER_UI_RECOVERY_FOLDER_H_

#include <QDateTime>
#include <QLockFile>
#include <QString>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/io/project_writer.h"

namespace mulciber {

// What a recovery copy is a copy of.
struct RecoverySource {
  std::filesystem::path path;         // The 3MF file of the document. Empty if there is none yet.
  std::optional<FileStamp> stamp;     // Of that file, when it was read or written.
  std::filesystem::path source_path;  // What the objects were imported from. May be empty.
};

// The folder in which one document keeps its recovery copy. It is locked for as long as this
// exists, so that another running Mulciber leaves it alone. After a crash, nobody has the lock.
//
// A copy only counts once SetCopy() has written down that it is complete.
class RecoveryFolder {
 public:
  // Null if it can't be made. Each folder has a new name in `root`.
  static std::unique_ptr<RecoveryFolder> Create(const std::filesystem::path& root);
  // Those that were left by a crash and have a copy, newest first. Removes what is of no use.
  static std::vector<std::unique_ptr<RecoveryFolder>> FindLeft(const std::filesystem::path& root);

  // A place for the next copy, which is neither the present one nor `used`.
  std::filesystem::path NextFile(const std::filesystem::path& used) const;
  // From now on, `file` is the copy. The one before is removed, unless it is `used`.
  bool SetCopy(const std::filesystem::path& file, const RecoverySource& source,
               const std::filesystem::path& used);
  // There is no copy any more. Keeps the file `used`.
  void Clear(const std::filesystem::path& used);
  // Removes the whole folder. Nothing else may be called afterwards.
  void Remove();

  // Empty if there is none.
  const std::filesystem::path& copy() const { return copy_; }
  const RecoverySource& source() const { return source_; }
  QDateTime TimeOfCopy() const;
  // The name of the folder.
  QString name() const;

 private:
  explicit RecoveryFolder(std::filesystem::path folder);
  bool ReadRecord();
  void RemoveFiles(const std::filesystem::path& except);

  std::filesystem::path folder_;
  std::unique_ptr<QLockFile> lock_;
  std::filesystem::path copy_;
  RecoverySource source_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_RECOVERY_FOLDER_H_
