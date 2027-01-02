#ifndef MULCIBER_UI_OBJECT_CHANGE_TOOL_H_
#define MULCIBER_UI_OBJECT_CHANGE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <functional>
#include <memory>
#include <variant>
#include <vector>

#include "core/document/changed_objects.h"
#include "core/geometry/solids.h"
#include "document_model.h"

namespace mulciber {

// What tools that change the surface of the selected objects have in common. They work in the
// background, and show the result before it is applied.
class ObjectChangeTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("Only its subclasses do something.")
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // The result for the newest settings isn't there yet.
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)
  // From 0 to 1.
  Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
  // What came out. Empty if there is no result.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)
  // Why it can't be done. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

 public:
  ~ObjectChangeTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  bool isWorking() const { return running_ != nullptr; }
  double progress() const { return progress_; }
  virtual QString summary() const = 0;
  QString problem() const { return problem_; }
  bool canApply() const { return preview() != nullptr; }

  // Changes the document, as one undo step, and ends.
  Q_INVOKABLE void apply();

  // The document with the changed objects, or null if there is nothing to show.
  ScenePtr preview() const;

 signals:
  void documentChanged();
  void changed();
  void progressChanged();

 protected:
  // A text says what went wrong.
  using Result = std::variant<std::shared_ptr<const ChangedObjects>, ObjectChangeError, QString>;
  // Runs on another thread.
  using Job = std::function<Result(const Scene&, SolidProgress&)>;

  explicit ObjectChangeTool(QObject* parent);

  // With the settings as they are now.
  virtual Job MakeJob() const = 0;
  // Of the undo step.
  virtual QString name() const = 0;
  virtual QString TextOf(ObjectChangeError error) const = 0;
  // True if it also works without any objects.
  virtual bool worksWithoutObjects() const { return false; }
  // Makes the result the document, as one undo step.
  virtual void Commit(const ChangedObjects& result);
  // Other objects were selected.
  virtual void ObjectsChanged() {}

  // Works out the result again.
  void Start();
  const std::vector<ObjectId>& objects() const { return objects_; }
  // For the settings now, or null.
  const ChangedObjects* result() const { return result_.get(); }
  const std::shared_ptr<const ChangedObjects>& shared_result() const { return result_; }

  void timerEvent(QTimerEvent* event) override;

 private:
  // Begins again with the objects that are selected now.
  void Restart();
  void StopWork();
  void SetProgress(double progress);
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  std::vector<ObjectId> objects_;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  int timer_ = 0;
  double progress_ = 1;
  std::shared_ptr<const ChangedObjects> result_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_OBJECT_CHANGE_TOOL_H_
