#ifndef MULCIBER_UI_SOLID_TOOL_H_
#define MULCIBER_UI_SOLID_TOOL_H_

#include <QColor>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QtQmlIntegration>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/combine.h"
#include "core/document/split_view.h"
#include "core/profile/settings.h"
#include "core/view/tilted_plane.h"
#include "document_model.h"

namespace mulciber {

// One entry of a list for the user.
struct SurfaceChoice {
  Q_GADGET
  QML_VALUE_TYPE(surfaceChoice)
  Q_PROPERTY(QString name MEMBER name CONSTANT)
  Q_PROPERTY(QColor color MEMBER color CONSTANT)  // Transparent if it depends on the objects.

 public:
  QString name;
  QColor color;
  CuttingSettings setting;  // What is remembered if the user takes it.
};

// Merges, subtracts, intersects, splits or joins the selected objects. Shows the result before it
// is applied, and works in the background. Ends when the document or the selection changes.
class SolidTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  // A number from Mode.
  Q_PROPERTY(int mode READ mode NOTIFY modeChanged)
  // The object that is kept, and those that are merged with it or cut it.
  Q_PROPERTY(QString baseName READ baseName NOTIFY requestChanged)
  Q_PROPERTY(QStringList otherNames READ otherNames NOTIFY requestChanged)
  Q_PROPERTY(bool keepsOthers READ keepsOthers WRITE setKeepsOthers NOTIFY requestChanged)
  // For subtracting: the others become holes that the slicer cuts, and that can still be moved.
  Q_PROPERTY(bool makesHoles READ makesHoles WRITE setMakesHoles NOTIFY requestChanged)
  // A number from mulciber::KeptSide.
  Q_PROPERTY(int keptSide READ keptSide WRITE setKeptSide NOTIFY requestChanged)
  // How far the plane is from the corner of the building plate, in millimeters. For a level one,
  // its height.
  Q_PROPERTY(double planePosition READ planePosition WRITE setPlanePosition NOTIFY requestChanged)
  // Where the arrow of the plane leans to, in degrees. It points up if both are 0.
  Q_PROPERTY(double leanBack READ leanBack WRITE setLeanBack NOTIFY requestChanged)
  Q_PROPERTY(double leanRight READ leanRight WRITE setLeanRight NOTIFY requestChanged)
  // How far the two sides are shown from each other, from 0 to 1. Only for looking inside.
  Q_PROPERTY(double pullApart READ pullApart WRITE setPullApart NOTIFY pullApartChanged)
  // True while the result is being worked out.
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY stateChanged)
  // From 0 to 1, or -1 if it isn't taking long.
  Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
  // True if there is a result, and it is up to date.
  Q_PROPERTY(bool canApply READ canApply NOTIFY stateChanged)
  // For joining, in millimeters: how far apart faces and openings may be, and how far corners at
  // the edge of an opening may move to fit.
  Q_PROPERTY(double largestGap READ largestGap WRITE setLargestGap NOTIFY requestChanged)
  Q_PROPERTY(double largestMove READ largestMove WRITE setLargestMove NOTIFY requestChanged)
  // True if there are openings, so that the second one matters.
  Q_PROPERTY(bool joinsOpenings READ joinsOpenings NOTIFY stateChanged)
  // True if openings were paired by hand.
  Q_PROPERTY(bool pairsByHand READ pairsByHand NOTIFY requestChanged)
  // For solids: whether the others are moved so that holes that meet are in line, and whether that
  // makes a difference.
  Q_PROPERTY(bool linesUpHoles READ linesUpHoles WRITE setLinesUpHoles NOTIFY requestChanged)
  Q_PROPERTY(bool canLineUpHoles READ canLineUpHoles NOTIFY stateChanged)
  // What the result is like, if there is something to say. Empty while there is none.
  Q_PROPERTY(QString note READ note NOTIFY stateChanged)
  // What to show of all these: what to do next, the problem, or the note.
  Q_PROPERTY(QString hint READ hint NOTIFY stateChanged)
  // Why there is no result. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
  // True if that is an object that isn't a solid.
  Q_PROPERTY(bool needsRepair READ needsRepair NOTIFY stateChanged)
  // Whether colors and painting stay on what is left. Remembered in the settings, as is the next.
  Q_PROPERTY(bool keepsPainting READ keepsPainting WRITE setKeepsPainting NOTIFY requestChanged)
  // True if that makes a difference.
  Q_PROPERTY(bool choosesPainting READ choosesPainting NOTIFY requestChanged)
  // What color the surfaces inside a cut can get, or empty if there is nothing to choose.
  Q_PROPERTY(
      QList<mulciber::SurfaceChoice> surfaceChoices READ surfaceChoices NOTIFY requestChanged)
  Q_PROPERTY(int surfaceChoice READ surfaceChoice WRITE setSurfaceChoice NOTIFY requestChanged)

 public:
  // The numbers are used in QML. The first three are those of BooleanOperation.
  enum class Mode {
    kNone = -1,
    kMerge,
    kSubtract,
    kIntersect,
    kSplit,
    kCutHoles,
    kJoin,
    kSubtractFromAll
  };

  explicit SolidTool(QObject* parent = nullptr);
  ~SolidTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  int mode() const { return static_cast<int>(mode_); }
  bool is_active() const { return mode_ != Mode::kNone; }
  QString baseName() const;
  QStringList otherNames() const;
  bool keepsOthers() const { return keeps_others_; }
  void setKeepsOthers(bool value);
  bool makesHoles() const { return makes_holes_; }
  void setMakesHoles(bool value);
  int keptSide() const { return static_cast<int>(kept_side_); }
  void setKeptSide(int side);
  double planePosition() const;
  void setPlanePosition(double millimeters);
  double leanBack() const { return plane_.lean_back; }
  void setLeanBack(double degrees);
  double leanRight() const { return plane_.lean_right; }
  void setLeanRight(double degrees);
  double pullApart() const { return pull_apart_; }
  void setPullApart(double part);
  bool isWorking() const { return running_ != nullptr; }
  double progress() const { return progress_; }
  bool canApply() const { return result_ != nullptr && running_ == nullptr; }
  QString problem() const { return problem_; }
  double largestGap() const { return largest_gap_; }
  void setLargestGap(double millimeters);
  double largestMove() const { return largest_move_; }
  void setLargestMove(double millimeters);
  bool joinsOpenings() const { return edges_.are_openings; }
  bool pairsByHand() const { return !choice_.pairs.empty() || !choice_.left_open.empty(); }
  bool linesUpHoles() const { return lines_up_holes_; }
  void setLinesUpHoles(bool value);
  bool canLineUpHoles() const { return lines_up_holes_ || has_shifted_holes_; }
  // Forgets the pairs that were made by hand.
  Q_INVOKABLE void pairAutomatically();
  QString note() const { return note_; }
  QString hint() const;
  // For Mode::kJoin: the openings, or the holes in the faces that are joined.
  const JoinEdges& join_edges() const { return edges_; }
  // The opening that was clicked and waits for another one.
  std::optional<std::size_t> picked_opening() const { return picked_opening_; }
  // The first click picks an opening, and the second its partner. The same one again leaves it
  // open, or if it was left open, lets it find a partner by itself.
  void ClickOpening(std::size_t opening);
  bool needsRepair() const { return broken_object_.has_value(); }
  std::optional<ObjectId> broken_object() const { return broken_object_; }
  bool keepsPainting() const { return painting_.keeps_painting; }
  void setKeepsPainting(bool value);
  bool choosesPainting() const;
  QList<SurfaceChoice> surfaceChoices() const;
  int surfaceChoice() const;
  void setSurfaceChoice(int index);

  // Begins with what is selected. The first object that was selected is the one that is kept.
  // When subtracting from all, it cuts like the others, so none is kept.
  // Does nothing if too few are selected: merging, subtracting and intersecting need two. Cutting
  // holes needs one that has some. If only a hole is selected, the others stay.
  void Start(Mode mode);
  Q_INVOKABLE void cancel();
  // Changes the document, as one undo step. Does nothing unless canApply is true.
  Q_INVOKABLE void apply();
  // Keeps the next of the selected objects instead.
  Q_INVOKABLE void swap();

  // For Mode::kSplit: where the plane cuts now, even if there is no result. Null otherwise.
  const std::shared_ptr<const SplitView>& split_view() const { return split_view_; }
  // The normal is the arrow.
  Cut split_plane() const { return {plane_.point, plane_.Arrow()}; }
  // Between the two sides, in millimeters. 0 unless both are kept.
  double SplitGap() const;
  KeptSide kept_side() const { return kept_side_; }

  // The document with the result, or null while there is none.
  ScenePtr preview() const;
  // What is kept, and what cuts it. There is a document.
  std::vector<Bounds> BaseBounds() const;
  std::vector<Bounds> OtherBounds() const;
  // The plane, for Mode::kSplit: its z axis is the arrow.
  Matrix4 plane_frame() const { return plane_.Frame(); }
  // Uses the place and the z axis of `frame`.
  void SetPlaneFrame(const Matrix4& frame);
  // The corners of the part of the plane that is shown.
  std::vector<Vec3d> PlaneOutline() const;

 signals:
  void documentChanged();
  void modeChanged();
  void requestChanged();
  void stateChanged();
  void progressChanged();
  void pullApartChanged();
  // preview() is another one.
  void previewChanged();

 private:
  struct Outcome {
    std::variant<CombineResult, CombineError> result;
    Scene preview;  // Empty if it is the result.
  };
  using Result = std::shared_ptr<const Outcome>;

  // `may_wait` lets work that is running finish first, so that dragging shows something.
  void RequestChanged(bool may_wait);
  void UpdateSplitView();
  void StopWork();
  void UseSettings();
  PaintingChoice painting() const;
  void StartWork();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);
  void ShowProgress();
  QString NameOf(ObjectId id) const;
  // The first few of them. Equal names are counted.
  QString NamesOf(const std::vector<InstanceId>& copies) const;
  // What was cut, and what wasn't because it is hidden or locked.
  QString DescribeCut(const CombineResult& result) const;
  QString DescribeLeftAlone(const std::vector<InstanceId>& copies) const;
  QString Describe(const CombineError& error) const;
  QString Describe(const JoinReport& report) const;
  void ForgetResult();
  // True if all objects are treated alike, so that none is the base.
  bool TreatsAllAlike() const { return mode_ == Mode::kSplit || mode_ == Mode::kCutHoles; }
  std::vector<Bounds> BoundsOf(const std::vector<InstanceId>& ids) const;

  QPointer<DocumentModel> document_;
  Mode mode_ = Mode::kNone;
  std::vector<InstanceId> objects_;  // The first is the base.
  std::optional<std::size_t> hole_;  // For kCutHoles, the only one. Otherwise all.
  bool keeps_others_ = false;
  bool makes_holes_ = false;
  KeptSide kept_side_ = KeptSide::kBoth;
  CuttingSettings painting_;
  Bounds selection_bounds_;
  Vec3d plane_corner_;  // Where its position is measured from, in the world.
  TiltedPlane plane_;
  double pull_apart_ = 0;
  double largest_gap_ = 0.5;
  double largest_move_ = 0;
  bool lines_up_holes_ = false;
  PairingChoice choice_;
  std::optional<std::size_t> picked_opening_;
  std::shared_ptr<const SplitView> split_view_;

  std::shared_ptr<SolidProgress> running_;  // Null while nothing is being worked out.
  bool is_outdated_ = false;                // What is running is no longer what is wanted.
  QTimer progress_timer_;
  double progress_ = -1;
  Result result_;     // Null unless it succeeded.
  ScenePtr preview_;  // From result_.
  QString problem_;
  QString note_;
  JoinEdges edges_;
  bool has_shifted_holes_ = false;
  std::optional<ObjectId> broken_object_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SOLID_TOOL_H_
