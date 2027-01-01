#ifndef MULCIBER_UI_MESH_CHANGE_TOOL_H_
#define MULCIBER_UI_MESH_CHANGE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <array>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/mesh_change.h"
#include "core/document/mesh_edit.h"
#include "core/view/pick.h"
#include "mesh_edit_tool.h"

namespace mulciber {

// Moves, turns, scales or extrudes what is selected in a mesh (AE6, AE14), by handles or numbers.
// Shows the result before it becomes an undo step.
class MeshChangeTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::MeshEditTool* edit READ edit WRITE setEdit NOTIFY editChanged REQUIRED)
  // A number from Mode. Goes back to Off when the mesh isn't edited anymore.
  Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY changed)
  // There is something selected that can be changed.
  Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY changed)

  // How far along each axis: in millimeters, degrees or percent.
  Q_PROPERTY(double x READ x WRITE setX NOTIFY changed)
  Q_PROPERTY(double y READ y WRITE setY NOTIFY changed)
  Q_PROPERTY(double z READ z WRITE setZ NOTIFY changed)
  // For Scale: one number is for all axes.
  Q_PROPERTY(bool isProportional READ isProportional WRITE setProportional NOTIFY changed)
  // What is around the selection follows less and less, up to this many millimeters away.
  Q_PROPERTY(double reach READ reach WRITE setReach NOTIFY changed)

  // For Extrude, in millimeters.
  Q_PROPERTY(double distance READ distance WRITE setDistance NOTIFY changed)
  // A number from Way.
  Q_PROPERTY(int way READ way WRITE setWay NOTIFY changed)
  // The next click on an edge says in which direction to go.
  Q_PROPERTY(bool isChoosingEdge READ isChoosingEdge NOTIFY changed)
  // Where it goes, with length 1. Setting one of them makes the way Free.
  Q_PROPERTY(double directionX READ directionX WRITE setDirectionX NOTIFY changed)
  Q_PROPERTY(double directionY READ directionY WRITE setDirectionY NOTIFY changed)
  Q_PROPERTY(double directionZ READ directionZ WRITE setDirectionZ NOTIFY changed)
  // Single vertices get a small face of this size around them.
  Q_PROPERTY(bool makesTips READ makesTips NOTIFY changed)
  Q_PROPERTY(double tipSize READ tipSize WRITE setTipSize NOTIFY changed)
  // The selection is a surface with nothing beside it, and can become a solid.
  Q_PROPERTY(bool isSheet READ isSheet NOTIFY changed)
  Q_PROPERTY(bool makesSolid READ makesSolid WRITE setMakesSolid NOTIFY changed)
  // Selected edges where a strip would be a fault.
  Q_PROPERTY(int closedEdges READ closedEdges NOTIFY changed)

  // For LineUp: the best plane, the same X, Y or Z, the best line, or along X, Y or Z.
  Q_PROPERTY(int lineUpTo READ lineUpTo WRITE setLineUpTo NOTIFY changed)
  // For Merge: all into one, or only those that are near.
  Q_PROPERTY(bool mergesAll READ mergesAll WRITE setMergesAll NOTIFY changed)
  Q_PROPERTY(double mergeDistance READ mergeDistance WRITE setMergeDistance NOTIFY changed)
  // For Divide: how often each edge is divided into halves.
  Q_PROPERTY(int times READ times WRITE setTimes NOTIFY changed)
  // For Remesh: how long the edges become, and whether sharp ones stay. Set to 0, the length is the
  // one that keeps the number of triangles. Shows the one that is used.
  Q_PROPERTY(double edgeLength READ edgeLength WRITE setEdgeLength NOTIFY changed)
  Q_PROPERTY(bool keepsSharp READ keepsSharp WRITE setKeepsSharp NOTIFY changed)
  // For Simplify: how many of the triangles stay, in percent, and how far the surface may move.
  Q_PROPERTY(double keptPercent READ keptPercent WRITE setKeptPercent NOTIFY changed)
  Q_PROPERTY(double largestChange READ largestChange WRITE setLargestChange NOTIFY changed)
  // For Smooth: from 1 to 100.
  Q_PROPERTY(int strength READ strength WRITE setStrength NOTIFY changed)
  // The mode is a repair. That works on the selection, or on the whole part if nothing is selected.
  Q_PROPERTY(bool isRepair READ isRepair NOTIFY changed)
  // The repair looks at the whole part, whatever is selected.
  Q_PROPERTY(bool ignoresSelection READ ignoresSelection NOTIFY changed)
  // For Stitch: how far open edges may be apart.
  Q_PROPERTY(double stitchDistance READ stitchDistance WRITE setStitchDistance NOTIFY changed)
  // For FillHoles: the longest outline to fill, or 0 for any, and a number from HoleFilling.
  Q_PROPERTY(double longestHole READ longestHole WRITE setLongestHole NOTIFY changed)
  Q_PROPERTY(int filling READ filling WRITE setFilling NOTIFY changed)
  // For Wrap: how exact it is, where 0 is chosen by the size, and which gaps are closed.
  Q_PROPERTY(double precision READ precision WRITE setPrecision NOTIFY changed)
  Q_PROPERTY(double widestGap READ widestGap WRITE setWidestGap NOTIFY changed)
  // For Thicken, in millimeters. The way is Normal for the hollow side, an axis, View or Free.
  Q_PROPERTY(double thickness READ thickness WRITE setThickness NOTIFY changed)
  Q_PROPERTY(bool otherSide READ otherSide WRITE setOtherSide NOTIFY changed)
  // The old surface may be cut where there is no room.
  Q_PROPERTY(bool mayCut READ mayCut WRITE setMayCut NOTIFY changed)
  // For SplitShared: surfaces inside that divide a solid go.
  Q_PROPERTY(bool removesWalls READ removesWalls WRITE setRemovesWalls NOTIFY changed)
  // What the result shown is like, in words. Often empty.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)

  // The numbers would change something, so there is something to apply or take back.
  Q_PROPERTY(bool isPending READ isPending NOTIFY changed)
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)
  // Why nothing is shown. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  // The places where it can't be done are marked.
  Q_PROPERTY(bool hasProblemPlace READ hasProblemPlace NOTIFY changed)

 public:
  // QML needs a capital at the start. The first ones after Off are in the order of ArrangeTool.
  // Those after Extrude have no handles, and are over when they are applied.
  // NOLINTBEGIN(readability-identifier-naming)
  enum class Mode {
    Off,
    Move,
    Rotate,
    Scale,
    Extrude,
    LineUp,
    Merge,
    AddFaces,
    Divide,
    Remesh,
    Simplify,
    Smooth,
    // The repairs.
    Stitch,
    FillHoles,
    TurnFaces,
    RemoveFaulty,
    SplitShared,
    ResolveCrossings,
    Wrap,
    // Not a repair, but it works on the same things.
    Thicken
  };
  // NOLINTEND(readability-identifier-naming)
  Q_ENUM(Mode)
  // The average of the surface, that of each corner, an axis, the line of view, an edge, or any.
  // NOLINTBEGIN(readability-identifier-naming)
  enum class Way { Normal, OwnNormal, X, Y, Z, View, Edge, Free };
  // NOLINTEND(readability-identifier-naming)
  Q_ENUM(Way)

  explicit MeshChangeTool(QObject* parent = nullptr);
  ~MeshChangeTool() override;

  MeshEditTool* edit() const { return edit_; }
  void setEdit(MeshEditTool* edit);
  int mode() const { return static_cast<int>(mode_); }
  void setMode(int mode);
  bool hasSelection() const { return extruded_.has_value() || isRepair(); }
  double x() const { return amounts_.x; }
  void setX(double value);
  double y() const { return amounts_.y; }
  void setY(double value);
  double z() const { return amounts_.z; }
  void setZ(double value);
  bool isProportional() const { return is_proportional_; }
  void setProportional(bool is_proportional);
  double reach() const { return reach_; }
  void setReach(double millimeters);
  double distance() const { return distance_; }
  void setDistance(double millimeters);
  int way() const { return static_cast<int>(way_); }
  void setWay(int way);
  bool isChoosingEdge() const { return mode_ == Mode::Extrude && way_ == Way::Edge && !edge_way_; }
  double directionX() const { return Direction().x; }
  void setDirectionX(double value);
  double directionY() const { return Direction().y; }
  void setDirectionY(double value);
  double directionZ() const { return Direction().z; }
  void setDirectionZ(double value);
  bool makesTips() const { return extruded_ && extruded_->makes_tips; }
  double tipSize() const { return tip_size_; }
  void setTipSize(double millimeters);
  bool isSheet() const { return extruded_ && extruded_->is_sheet; }
  bool makesSolid() const { return makes_solid_; }
  void setMakesSolid(bool makes_solid);
  int closedEdges() const { return extruded_ ? static_cast<int>(extruded_->closed_edges) : 0; }
  int lineUpTo() const { return static_cast<int>(line_up_to_); }
  void setLineUpTo(int line_up);
  bool mergesAll() const { return merges_all_; }
  void setMergesAll(bool merges_all);
  double mergeDistance() const { return merge_distance_; }
  void setMergeDistance(double millimeters);
  int times() const { return times_; }
  void setTimes(int times);
  double keptPercent() const { return kept_percent_; }
  void setKeptPercent(double percent);
  double largestChange() const { return largest_change_; }
  void setLargestChange(double millimeters);
  double edgeLength() const { return used_edge_length_; }
  void setEdgeLength(double millimeters);
  bool keepsSharp() const { return keeps_sharp_; }
  void setKeepsSharp(bool keeps);
  int strength() const { return strength_; }
  void setStrength(int percent);
  double precision() const { return precision_; }
  void setPrecision(double millimeters);
  double widestGap() const { return widest_gap_; }
  void setWidestGap(double millimeters);
  bool isRepair() const { return mode_ > Mode::Smooth; }
  bool ignoresSelection() const { return mode_ >= Mode::RemoveFaulty && mode_ < Mode::Wrap; }
  double stitchDistance() const { return stitch_distance_; }
  void setStitchDistance(double millimeters);
  double longestHole() const { return longest_hole_; }
  void setLongestHole(double millimeters);
  int filling() const { return static_cast<int>(filling_); }
  void setFilling(int filling);
  double thickness() const { return thickness_; }
  void setThickness(double millimeters);
  bool otherSide() const { return other_side_; }
  void setOtherSide(bool other_side);
  bool mayCut() const { return may_cut_; }
  void setMayCut(bool may_cut);
  bool removesWalls() const { return removes_walls_; }
  void setRemovesWalls(bool removes_walls);
  QString summary() const;
  bool isPending() const;
  bool isWorking() const { return running_ != nullptr; }
  bool canApply() const { return isPending() && !isWorking() && shown_ != nullptr; }
  QString problem() const { return problem_; }

  // As one undo step. After that, the same can be done again. If the result isn't ready yet, this
  // happens once it is.
  Q_INVOKABLE void apply();
  // Takes the numbers back.
  Q_INVOKABLE void reset();

  // Something selected has handles.
  bool HasHandles() const { return hasSelection() && mode_ <= Mode::Extrude; }
  // For the handles. The middle of the selection, where it will be, with the axes to change it
  // along. For Extrude, z is the direction. Only if there is a selection.
  Matrix4 HandleFrame() const;
  // While a handle is dragged: what happens in the frame that was there before. For all but
  // Extrude.
  void Drag(const Matrix4& frame, const Matrix4& change);
  // For Extrude.
  void SetDirection(const Vec3d& direction);
  // Where the camera is from here, for the next time that View is chosen.
  void SetViewDirection(const Vec3d& direction) { view_direction_ = direction; }
  void HoverEdge(const std::optional<PickHit>& hit);
  void ClickEdge(const std::optional<PickHit>& hit);
  // Something else can only be selected when nothing is pending.
  void RefuseClick();

  // Null if the document is shown as it is.
  ScenePtr preview() const { return shown_ ? ScenePtr(shown_, &shown_->objects.scene) : nullptr; }
  // Where the selection is shown. Null if there is nothing to show.
  const std::shared_ptr<const ElementLook>& look() const { return look_; }
  const ElementLook& hovered_edge() const { return hovered_edge_; }
  // Lines of an arrow that shows to which side a surface gets thicker. Often empty.
  const std::vector<std::array<Vec3d, 2>>& arrow() const { return arrow_; }
  // All places where it can't be done, in the world.
  struct ProblemPlace {
    Bounds bounds;
    Vec3d facing;  // From where they are seen best.
  };
  const std::optional<ProblemPlace>& problem_place() const { return problem_place_; }
  bool hasProblemPlace() const { return problem_place_.has_value(); }

 signals:
  void editChanged();
  void changed();

 private:
  // What is shown, and where the selection is then.
  struct Shown {
    ChangedObjects objects;
    std::shared_ptr<const ElementLook> look;
  };
  struct Failure {
    ObjectChangeError error = ObjectChangeError::kFailed;
    std::shared_ptr<const ElementLook> where;  // Null if that isn't known.
  };
  struct Result {
    std::variant<std::shared_ptr<const Shown>, Failure> done;
    std::optional<HollowSide> hollow_side;  // For Thicken.
  };

  void EditChanged();
  // All to what changes nothing.
  void ClearNumbers();
  void SetAmount(double Vec3d::*axis, double value);
  void SetDirectionPart(double Vec3d::*axis, double value);
  Vec3d Direction() const;
  // What the numbers do, in the world. For all but Extrude.
  Matrix4 ChangeByNumbers() const;
  // To change something along, in the world. Without a place.
  Matrix4 Axes() const;
  Vec3d Middle() const;
  Matrix4 World() const;
  void Update();
  // Sets one of the numbers, inside its limits.
  template <typename T>
  void Set(T& own, T value);
  // What to do for the mode and its numbers. Nothing if the part is flat.
  std::optional<MeshJob> MakeJob();
  QString NothingToDo() const;
  QString NothingToRepair() const;
  QString RepairSummary() const;
  QString ThickenSummary() const;
  QString FailureText(const Failure& failure) const;
  void MakeArrow();
  void ForgetLook();
  // Marks where it can't be done, or nothing if that isn't known.
  void MarkProblem(std::shared_ptr<const ElementLook> where);
  void StopWork();
  void StartWork();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);
  // Makes what is shown the document.
  void Commit();
  std::optional<std::uint32_t> EdgeAt(const std::optional<PickHit>& hit) const;

  QPointer<MeshEditTool> edit_;
  Mode mode_ = Mode::Off;
  int seen_selection_ = -1;  // The number that the following are about.
  MeshPtr seen_mesh_;
  std::optional<ToExtrude> extruded_;  // Nothing if nothing is selected.
  std::optional<Bounds> bounds_;       // Of the selection, in the world.

  Vec3d amounts_;
  bool is_proportional_ = true;
  std::optional<Matrix4> drag_;  // In the world. Counts instead of the numbers.
  double reach_ = 0;
  double distance_ = 0;
  Way way_ = Way::Normal;
  std::optional<Vec3d> edge_way_;
  Vec3d view_way_ = {0, 0, 1};
  Vec3d view_direction_ = {0, 0, 1};
  Vec3d free_way_ = {0, 0, 1};
  double tip_size_ = 1;
  bool makes_solid_ = true;
  ElementLook hovered_edge_;
  LineUp line_up_to_ = LineUp::kPlane;
  bool merges_all_ = true;
  double merge_distance_ = 0.1;
  int times_ = 1;
  double edge_length_ = 0;
  double used_edge_length_ = 0;
  bool keeps_sharp_ = true;
  double kept_percent_ = 50;
  double largest_change_ = 0.1;
  int strength_ = 25;
  double stitch_distance_ = 0.1;
  double longest_hole_ = 0;
  double precision_ = 0;
  double widest_gap_ = 0;
  HoleFilling filling_ = HoleFilling::kFlat;
  bool removes_walls_ = true;
  double thickness_ = 2;
  bool other_side_ = false;
  bool may_cut_ = false;
  std::optional<HollowSide> hollow_side_;  // In the world.
  std::vector<std::array<Vec3d, 2>> arrow_;

  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  Matrix4 running_change_;                  // What it does to the selection.
  bool running_moves_alike_ = true;         // All of it does that.
  bool is_outdated_ = false;                // Something has changed since that began.
  bool applies_when_ready_ = false;
  ScenePtr base_;  // What the result was made from.
  std::shared_ptr<const Shown> shown_;
  std::shared_ptr<const ElementLook> look_;
  QString problem_;
  std::optional<ProblemPlace> problem_place_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_MESH_CHANGE_TOOL_H_
