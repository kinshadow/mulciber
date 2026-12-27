#ifndef MULCIBER_UI_REPAIR_TOOL_H_
#define MULCIBER_UI_REPAIR_TOOL_H_

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QtQmlIntegration>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <variant>
#include <vector>

#include "core/document/repair_objects.h"
#include "document_model.h"
#include "fault_list_model.h"
#include "solid_tool.h"

namespace mulciber {

// Repairs objects in the background, shows how far it is, and then says what was changed. The
// document is changed once, at the end.
class RepairTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  // A number from State.
  Q_PROPERTY(int state READ state NOTIFY changed)
  // False while there is nothing worth showing: when idle, and during the first moments of a
  // repair.
  Q_PROPERTY(bool isShown READ isShown NOTIFY changed)
  // What is repaired: a name, or how many objects.
  Q_PROPERTY(QString subject READ subject NOTIFY changed)
  // Such as "Step 3 of 9: Filling holes".
  Q_PROPERTY(QString step READ step NOTIFY progressChanged)
  // From 0 to 1.
  Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
  Q_PROPERTY(QString faultsLeft READ faultsLeft NOTIFY progressChanged)
  Q_PROPERTY(QString memory READ memory NOTIFY progressChanged)
  // What is asked, what was done, or why it failed. The first line says it in short.
  Q_PROPERTY(QStringList report READ report NOTIFY changed)
  // True if the repair changed something.
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)

 public:
  // The numbers are used in QML.
  enum class State { kIdle, kAsking, kWorking, kDone, kFailed };

  explicit RepairTool(QObject* parent = nullptr);
  ~RepairTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  int state() const { return static_cast<int>(state_); }
  bool is_active() const { return state_ != State::kIdle; }
  bool is_working() const { return state_ == State::kWorking; }
  bool isShown() const { return is_active() && (!is_working() || is_slow_); }
  QString subject() const { return subject_; }
  QString step() const;
  double progress() const { return status_.fraction; }
  QString faultsLeft() const;
  QString memory() const;
  QStringList report() const { return report_; }
  bool canUndo() const { return state_ == State::kDone && has_changed_; }

  // Repairs what is selected, or everything that is faulty if nothing is.
  Q_INVOKABLE void start();
  // Only fills the hole in a row of `faults`.
  Q_INVOKABLE void startHole(const mulciber::FaultListModel* faults, int row);
  // Repairs the object that keeps `tool` from working, and ends that tool.
  Q_INVOKABLE void startFor(mulciber::SolidTool* tool);
  // Answers what is asked.
  Q_INVOKABLE void goOn();
  // Stops the repair, or closes the report.
  Q_INVOKABLE void cancel();
  // Takes the repair back, and closes the report.
  Q_INVOKABLE void undo();

  // The document as far as it is repaired, or null.
  ScenePtr preview() const { return preview_; }
  // The sides of the triangles that are being worked on, or that were changed.
  const std::vector<std::array<Vec3d, 2>>& lines() const { return lines_; }

 signals:
  void documentChanged();
  // The state, with all that belongs to it.
  void changed();
  void progressChanged();
  // preview() or lines() are others.
  void pictureChanged();

 private:
  using Result = std::shared_ptr<const std::variant<ObjectRepair, ObjectRepairError>>;

  struct Work {
    explicit Work(std::uint64_t limit) : memory(limit) {}

    RepairProgress progress;
    MemoryBudget memory;
  };

  void Begin(ObjectRepairRequest request);
  void Run();
  void Receive(const std::shared_ptr<Work>& work, const Result& result);
  void Finish(const ObjectRepair& repair);
  void Fail(const ObjectRepairError& error);
  void Stop();
  void Close();
  void ShowProgress();
  void ShowPreview();
  void DescribeResult();
  void AddLines(const MeshPtr& in_scene, const Mesh& mesh,
                const std::vector<std::uint32_t>& triangles);
  void DocumentChanged();
  QString NameOf(ObjectId id) const;

  QPointer<DocumentModel> document_;
  State state_ = State::kIdle;
  QString subject_;
  ObjectRepairRequest request_;
  std::uint64_t limit_ = MemoryBudget::kNoLimit;
  std::shared_ptr<Work> work_;  // Null unless something is being repaired.
  RepairProgress::Status status_;
  QTimer timer_;
  QElapsedTimer elapsed_;
  bool is_slow_ = false;
  bool is_applying_ = false;
  bool has_changed_ = false;
  std::map<MeshPtr, MeshPtr> finished_;  // What has become of each mesh so far, for the preview.
  ScenePtr preview_;
  std::vector<std::array<Vec3d, 2>> lines_;
  std::map<MeshPtr, RepairOutcome> outcomes_;  // After a repair.
  std::size_t lost_painting_ = 0;
  QStringList report_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_REPAIR_TOOL_H_
