#ifndef MULCIBER_UI_HOLLOW_TOOL_H_
#define MULCIBER_UI_HOLLOW_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/hollow.h"
#include "core/geometry/mesh_features.h"
#include "core/view/pick.h"
#include "document_model.h"

namespace mulciber {

// Hollows the selected object (ME3). Clicks on it add drain holes. Shows the result before it is
// applied. Thickness and width stay for the next object.
class HollowTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // In millimeters.
  Q_PROPERTY(double wall READ wall WRITE setWall NOTIFY changed)
  Q_PROPERTY(double drainWidth READ drainWidth WRITE setDrainWidth NOTIFY changed)
  Q_PROPERTY(int drainCount READ drainCount NOTIFY changed)
  // The space for the drain holes to go into is known.
  Q_PROPERTY(bool canDrain READ canDrain NOTIFY changed)
  // The result for the newest settings isn't there yet.
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)
  // From 0 to 1. Only while the space inside is looked for, and otherwise 1.
  Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
  // How much goes. Empty if that isn't known.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)
  // Why it can't be done, or what is wrong with a drain hole. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

 public:
  explicit HollowTool(QObject* parent = nullptr);
  ~HollowTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  double wall() const { return wall_; }
  void setWall(double millimeters);
  double drainWidth() const { return drain_width_; }
  void setDrainWidth(double millimeters);
  int drainCount() const { return static_cast<int>(drains_.size()); }
  bool canDrain() const { return cavity_ != nullptr; }
  bool isWorking() const { return running_ != nullptr; }
  double progress() const { return progress_; }
  QString summary() const;
  QString problem() const { return problem_; }
  bool canApply() const { return preview_ != nullptr && !isWorking(); }

  Q_INVOKABLE void addDrainAtBottom();
  Q_INVOKABLE void removeLastDrain();
  // Changes the document, as one undo step, and ends.
  Q_INVOKABLE void apply();

  // What is under the pointer.
  void Hover(const std::optional<PickHit>& hit);
  void Click(const PickHit& hit);

  // To show in the view. The edge of the hole that a click would make.
  const std::optional<Feature>& hovered() const { return hovered_; }
  // The document with the hollow object, or null if there is nothing to show.
  const ScenePtr& preview() const { return preview_; }

 signals:
  void documentChanged();
  void changed();
  void progressChanged();

 protected:
  void timerEvent(QTimerEvent* event) override;

 private:
  using CavityResult = std::shared_ptr<const std::variant<ObjectCavity, CavityError>>;
  using SceneResult = std::shared_ptr<const std::variant<Scene, CavityError>>;

  // Begins again with the object that is selected now.
  void Restart();
  void StopWork();
  void SetProgress(double progress);
  void FindSpace();
  void ReceiveSpace(const std::shared_ptr<SolidProgress>& work, const CavityResult& result);
  void MakePreview();
  void ReceivePreview(const std::shared_ptr<SolidProgress>& work, const SceneResult& result);
  void AddDrain(const DrainHole& drain);
  double LongestDrain() const;

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  double wall_ = 2;
  double drain_width_ = 4;
  std::optional<InstanceId> copy_;
  std::vector<DrainHole> drains_;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  int timer_ = 0;
  double progress_ = 1;
  std::shared_ptr<const ObjectCavity> cavity_;  // For the wall now, or null.
  std::optional<Feature> hovered_;
  ScenePtr preview_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_HOLLOW_TOOL_H_
