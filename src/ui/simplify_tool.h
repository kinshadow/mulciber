#ifndef MULCIBER_UI_SIMPLIFY_TOOL_H_
#define MULCIBER_UI_SIMPLIFY_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <memory>
#include <variant>
#include <vector>

#include "core/document/simplify_objects.h"
#include "document_model.h"

namespace mulciber {

// Makes the selected objects of fewer triangles (ME1). Shows the result before it is applied. The
// largest change stays for the next objects.
class SimplifyTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // Ends at a number of triangles, and otherwise at a distance.
  Q_PROPERTY(bool byCount READ byCount WRITE setByCount NOTIFY changed)
  // How far the surface may move, in millimeters.
  Q_PROPERTY(double change READ change WRITE setChange NOTIFY changed)
  // Of all selected objects together. Half of what they have, until another is chosen.
  Q_PROPERTY(int count READ count WRITE setCount NOTIFY changed)
  // The result for the newest settings isn't there yet.
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)
  // From 0 to 1.
  Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
  // Counts before and after, and the change. Empty if there is no result.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)
  // Why it can't be done. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

 public:
  explicit SimplifyTool(QObject* parent = nullptr);
  ~SimplifyTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  bool byCount() const { return by_count_; }
  void setByCount(bool by_count);
  double change() const { return change_mm_; }
  void setChange(double millimeters);
  int count() const { return count_; }
  void setCount(int count);
  bool isWorking() const { return running_ != nullptr; }
  double progress() const { return progress_; }
  QString summary() const;
  QString problem() const { return problem_; }
  bool canApply() const { return preview() != nullptr; }

  // Changes the document, as one undo step, and ends.
  Q_INVOKABLE void apply();

  // The document with the simplified objects, or null if there is nothing to show.
  ScenePtr preview() const;

 signals:
  void documentChanged();
  void changed();
  void progressChanged();

 protected:
  void timerEvent(QTimerEvent* event) override;

 private:
  using Result = std::shared_ptr<const std::variant<SimplifiedObjects, SimplifyError>>;

  // Begins again with the objects that are selected now.
  void Restart();
  void StopWork();
  void SetProgress(double progress);
  void Start();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  bool by_count_ = false;
  double change_mm_ = 0.05;
  int count_ = 0;
  std::vector<ObjectId> objects_;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  int timer_ = 0;
  double progress_ = 1;
  std::shared_ptr<const SimplifiedObjects> result_;  // For the settings now, or null.
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SIMPLIFY_TOOL_H_
