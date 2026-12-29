#ifndef MULCIBER_UI_PROFILE_TRANSFER_H_
#define MULCIBER_UI_PROFILE_TRANSFER_H_

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration>
#include <optional>

#include "core/profile/profile.h"

namespace mulciber {

// Exports, imports and resets the user's settings, or groups of them. First, one of the start
// functions prepares it. Then the user looks at `sections` and chooses. Nothing changes until
// finish() or exportTo().
class ProfileTransfer : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(int mode READ mode NOTIFY sectionsChanged)
  // The name of the file that is imported.
  Q_PROPERTY(QString fileName READ fileName NOTIFY sectionsChanged)
  // The groups that there are to choose from. Each has "id", "name", "isChosen", "changes" (what
  // it would change, in words) and "warning", which may be empty.
  Q_PROPERTY(QVariantList sections READ sections NOTIFY sectionsChanged)
  // How many entries of the file aren't understood.
  Q_PROPERTY(int noteCount READ noteCount NOTIFY sectionsChanged)
  // Whether importing a group gives its defaults to whatever the file doesn't mention.
  Q_PROPERTY(bool resetsOthers READ resetsOthers WRITE setResetsOthers NOTIFY sectionsChanged)
  // Whether anything is chosen that can be done.
  Q_PROPERTY(bool canFinish READ canFinish NOTIFY chosenChanged)

 public:
  // QML only knows names that start with a capital letter.
  // NOLINTNEXTLINE(readability-identifier-naming)
  enum Mode { Nothing, Exporting, Importing, Resetting };
  Q_ENUM(Mode)

  explicit ProfileTransfer(QObject* parent = nullptr);

  int mode() const { return mode_; }
  QString fileName() const { return file_name_; }
  QVariantList sections() const;
  int noteCount() const { return imported_ ? static_cast<int>(imported_->notes.size()) : 0; }
  bool resetsOthers() const { return resets_others_; }
  void setResetsOthers(bool value);
  bool canFinish() const;

  // Whether a file may be a profile, by its name.
  Q_INVOKABLE static bool isProfile(const QUrl& file);

  Q_INVOKABLE void startExport();
  // Only which input does what. Call exportTo() next.
  Q_INVOKABLE void startControlsExport();
  // False if the file isn't a profile, after failed().
  Q_INVOKABLE bool startImport(const QUrl& file);
  // The same with only the controls of the file, whatever else it has.
  Q_INVOKABLE bool startControlsImport(const QUrl& file);
  Q_INVOKABLE void startReset();
  Q_INVOKABLE void choose(int section, bool is_chosen);

  // Writes the chosen groups.
  Q_INVOKABLE void exportTo(const QUrl& file) const;
  // Imports or resets the chosen groups.
  Q_INVOKABLE void finish();

 signals:
  void sectionsChanged();
  void chosenChanged();
  void failed(const QString& message) const;

 private:
  bool StartImport(const QUrl& file, const ProfileSections& wanted);
  void Start(Mode mode, const ProfileSections& available, const ProfileSections& chosen);
  // What all available groups would be after importing or resetting them.
  Settings Target() const;

  Mode mode_ = Nothing;
  QString file_name_;
  ProfileSections available_;
  ProfileSections chosen_;
  std::optional<ImportedProfile> imported_;
  bool resets_others_ = true;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_PROFILE_TRANSFER_H_
