#ifndef MULCIBER_UI_DOCUMENT_MODEL_H_
#define MULCIBER_UI_DOCUMENT_MODEL_H_

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QtQmlIntegration>
#include <memory>
#include <variant>

#include "core/document/document.h"
#include "core/io/project_reader.h"
#include "mesh_checker.h"

namespace mulciber {

// Gives QML access to a document.
class DocumentModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(int objectCount READ objectCount NOTIFY changed)
  Q_PROPERTY(qint64 triangleCount READ triangleCount NOTIFY changed)
  // The names of the steps, such as "Add Box", or empty if there is none.
  Q_PROPERTY(QString undoName READ undoName NOTIFY changed)
  Q_PROPERTY(QString redoName READ redoName NOTIFY changed)
  // The name of the open file without its folder, or empty.
  Q_PROPERTY(QString fileName READ fileName NOTIFY opened)
  // True if opening another file would lose something.
  Q_PROPERTY(bool hasChanges READ hasChanges NOTIFY changed)
  // The name of the file that is being opened, or empty.
  Q_PROPERTY(QString loadingName READ loadingName NOTIFY loadingNameChanged)
  Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
  Q_PROPERTY(double loadingProgress READ loadingProgress NOTIFY loadingProgressChanged)

 public:
  explicit DocumentModel(QObject* parent = nullptr);
  ~DocumentModel() override;

  const ScenePtr& scene() const { return document_.scene(); }
  int objectCount() const;
  qint64 triangleCount() const;

  // Copies that no longer exist are taken out. Not part of undo.
  const Selection& selection() const { return selection_; }
  int selectedCount() const { return static_cast<int>(selection_.size()); }
  void SetSelection(Selection selection);
  void ToggleSelected(const InstanceId& instance);
  Q_INVOKABLE void selectAll();
  Q_INVOKABLE void clearSelection();

  // What is wrong with each mesh, as far as it was checked. Never null.
  const std::shared_ptr<const MeshReports>& reports() const { return checker_.reports(); }

  QString undoName() const;
  QString redoName() const;

  QString fileName() const { return file_name_; }
  bool hasChanges() const { return document_.undo_name().has_value(); }
  QString loadingName() const { return loading_name_; }
  double loadingProgress() const;

  // Opens a 3MF file in the background, in place of everything. Emits opened() or openFailed().
  // If a file is already being opened, that is canceled.
  Q_INVOKABLE void open(const QUrl& file);
  Q_INVOKABLE void cancelOpening();

  // Adds a 20 mm cube to the right of what is there.
  Q_INVOKABLE void addBox();
  // Adds a sphere with about this many triangles. For measuring speed.
  Q_INVOKABLE void addTestSphere(int triangles);
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();

 signals:
  void changed();
  void selectionChanged();
  // reports() has more in it. Some time after changed(), since checking is done in the background.
  void meshesChecked();
  // `notice` says what the user should know about the file. Often empty.
  void opened(const QString& notice);
  void openFailed(const QString& message);
  void loadingNameChanged();
  void loadingProgressChanged();

 private:
  void SceneChanged();
  void Add(const QString& name, MeshPtr mesh);
  void FinishOpening(const QString& name, std::variant<LoadedProject, LoadError> result);

  Document document_;
  Selection selection_;
  MeshChecker checker_;
  QString file_name_;
  QString loading_name_;
  std::shared_ptr<LoadProgress> progress_;  // Null unless a file is being opened.
  QTimer progress_timer_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_DOCUMENT_MODEL_H_
