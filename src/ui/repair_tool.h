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
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/repair_comparison.h"
#include "core/document/repair_objects.h"
#include "document_model.h"
#include "fault_list_model.h"
#include "repair_scripts.h"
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
  // What is done, such as "Repair", or the name of a script.
  Q_PROPERTY(QString title READ title NOTIFY changed)
  // True if it has several steps, so that it can be stopped between them.
  Q_PROPERTY(bool hasSteps READ hasSteps NOTIFY changed)
  // True if a finished step has changed something, so that it is worth keeping.
  Q_PROPERTY(bool canStopHere READ canStopHere NOTIFY progressChanged)
  // True if faults are left that only a new surface can end, and after a rebuild.
  Q_PROPERTY(bool canRebuild READ canRebuild NOTIFY changed)
  // True if the next one would take the place of the last.
  Q_PROPERTY(bool isRebuilt READ isRebuilt NOTIFY changed)
  // In millimeters. This is the precision that will be used. Set it to 0 for one that fits.
  Q_PROPERTY(double rebuildPrecision READ rebuildPrecision WRITE setRebuildPrecision NOTIFY changed)
  Q_PROPERTY(double rebuildGap READ rebuildGap WRITE setRebuildGap NOTIFY changed)
  // What to expect with these.
  Q_PROPERTY(QString rebuildNote READ rebuildNote NOTIFY changed)
  // A number from Shown: what is in the view after a repair.
  Q_PROPERTY(int shown READ shown WRITE setShown NOTIFY changed)
  // How far the shape changed, or what is done to find that out. Empty unless compared.
  Q_PROPERTY(QString change READ change NOTIFY changed)
  Q_PROPERTY(bool hasChangePlace READ hasChangePlace NOTIFY changed)

 public:
  // The numbers are used in QML.
  enum class State { kIdle, kAsking, kWorking, kDone, kFailed };

  // Capitalized names since QML needs them.
  // NOLINTNEXTLINE(readability-identifier-naming)
  enum Shown { Result, Both, Original };
  Q_ENUM(Shown)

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

  QString title() const { return title_; }
  bool hasSteps() const { return has_steps_; }
  bool canStopHere() const { return is_working() && !is_stopping_ && status_.changes > 0; }
  bool canRebuild() const { return can_rebuild_; }
  bool isRebuilt() const { return can_rebuild_ && is_rebuild_; }
  double rebuildPrecision() const { return used_precision_mm_; }
  void setRebuildPrecision(double millimeters);
  double rebuildGap() const { return gap_mm_; }
  void setRebuildGap(double millimeters);
  QString rebuildNote() const { return rebuild_note_; }
  int shown() const { return shown_; }
  void setShown(int shown);
  QString change() const;
  bool hasChangePlace() const { return comparison_ && comparison_->place; }

  // Repairs what is selected, or everything that is faulty if nothing is.
  Q_INVOKABLE void start();
  // Only fills the hole in a row of `faults`.
  Q_INVOKABLE void startHole(const mulciber::FaultListModel* faults, int row);
  // Repairs the object that keeps `tool` from working, and ends that tool.
  Q_INVOKABLE void startFor(mulciber::SolidTool* tool);
  // Runs the chosen one of `scripts` on what is selected, or on everything if nothing is. It may
  // need `memory_mib`, or any amount if that is 0.
  Q_INVOKABLE void startScript(const mulciber::RepairScripts* scripts, int memory_mib);
  // Makes a new surface around the objects that still have faults after a repair. After a rebuild,
  // it does that again from the shape before.
  Q_INVOKABLE void rebuild();
  // Answers what is asked.
  Q_INVOKABLE void goOn();
  // Ends the repair with the steps that are finished.
  Q_INVOKABLE void stopHere();
  // Stops the repair, or closes the report.
  Q_INVOKABLE void cancel();
  // Takes the repair back, and closes the report.
  Q_INVOKABLE void undo();

  // The document as far as it is repaired, or null.
  ScenePtr preview() const { return preview_; }
  // The sides of the triangles that are being worked on, or that were changed.
  const std::vector<std::array<Vec3d, 2>>& lines() const { return lines_; }
  // Where the shape changed most, while it is compared.
  std::optional<std::array<Vec3d, 2>> change_place() const {
    return comparison_ && shown_ != Result ? comparison_->place : std::nullopt;
  }

 signals:
  void documentChanged();
  // The state, with all that belongs to it.
  void changed();
  void progressChanged();
  // preview() or lines() are others.
  void pictureChanged();

 private:
  using Finished = std::shared_ptr<const std::variant<ObjectRepair, ObjectRepairError>>;
  using Outcomes = std::map<MeshPtr, RepairOutcome>;

  struct Work {
    explicit Work(std::uint64_t limit) : memory(limit) {}

    RepairProgress progress;
    MemoryBudget memory;
  };

  // What is selected, or all that isn't hidden or locked if nothing is.
  std::vector<ObjectId> Chosen(bool only_faulty) const;
  bool IsFaulty(const Object& object, bool if_unknown) const;
  // Repairs `source`, or the document if it is null.
  void Begin(ObjectRepairRequest request, const QString& title, std::uint64_t limit,
             ScenePtr source = nullptr);
  void Run();
  // What a rebuild would do now.
  ObjectRepairRequest NextRebuild() const;
  void DescribeRebuild();
  void Receive(const std::shared_ptr<Work>& work, const Finished& result);
  void Finish(const std::shared_ptr<const ObjectRepair>& repair);
  void Compare();
  void AddChangedLines();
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
  QString title_;
  bool has_steps_ = false;
  bool is_stopping_ = false;
  bool was_stopped_ = false;
  bool can_rebuild_ = false;
  bool is_rebuild_ = false;
  ScenePtr source_;          // What is repaired. Not the document if a rebuild is done again.
  double precision_mm_ = 0;  // As the user wants it. 0 for one that fits.
  double used_precision_mm_ = 0;
  double gap_mm_ = 0;
  QString rebuild_note_;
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
  std::shared_ptr<const Outcomes> outcomes_;  // After a repair. By the meshes before.
  ScenePtr before_;                           // The document before it.
  int shown_ = Result;
  // Set to end the comparison that is being made. Null if none is.
  std::shared_ptr<std::atomic<bool>> stops_comparing_;
  std::shared_ptr<const RepairComparison> comparison_;
  bool has_failed_to_compare_ = false;
  QStringList report_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_REPAIR_TOOL_H_
