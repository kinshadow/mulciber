#ifndef MULCIBER_UI_COPY_TOOL_H_
#define MULCIBER_UI_COPY_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <cstddef>
#include <optional>
#include <vector>

#include "core/document/copies.h"
#include "core/geometry/mesh_features.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Makes several copies of the selection: in rows, in a circle, or mirrored (TR7, DT10). Shows them
// before they are added. The numbers stay for the next time, but not what was clicked.
class CopyTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  // Only possible while something is selected.
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // A number from Pattern.
  Q_PROPERTY(int pattern READ pattern WRITE setPattern NOTIFY changed)
  // For rows, along each axis.
  Q_PROPERTY(int countX READ countX WRITE setCountX NOTIFY changed)
  Q_PROPERTY(int countY READ countY WRITE setCountY NOTIFY changed)
  Q_PROPERTY(int countZ READ countZ WRITE setCountZ NOTIFY changed)
  // In millimeters.
  Q_PROPERTY(double gapX READ gapX WRITE setGapX NOTIFY changed)
  Q_PROPERTY(double gapY READ gapY WRITE setGapY NOTIFY changed)
  Q_PROPERTY(double gapZ READ gapZ WRITE setGapZ NOTIFY changed)
  // For a circle.
  Q_PROPERTY(int count READ count WRITE setCount NOTIFY changed)
  Q_PROPERTY(double radius READ radius WRITE setRadius NOTIFY changed)
  Q_PROPERTY(double sweep READ sweep WRITE setSweep NOTIFY changed)
  Q_PROPERTY(bool turnsAlong READ turnsAlong WRITE setTurnsAlong NOTIFY changed)
  // The number of the axis, if nothing was clicked.
  Q_PROPERTY(int axis READ axis WRITE setAxis NOTIFY changed)
  // For mirroring, a number from Side. The gap is between the two.
  Q_PROPERTY(int side READ side WRITE setSide NOTIFY changed)
  Q_PROPERTY(double mirrorGap READ mirrorGap WRITE setMirrorGap NOTIFY changed)
  // Whether a part is copied, such as a hole. Then the object is the usual middle.
  Q_PROPERTY(bool isPart READ isPart NOTIFY changed)
  // Whether something was clicked to go around, or to mirror at.
  Q_PROPERTY(bool hasPlace READ hasPlace NOTIFY changed)
  // Why it can't be done, or why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

 public:
  // The numbers are used in QML.
  enum class Pattern { kRows, kCircle, kMirror };
  enum class Side { kRight, kLeft, kBack, kFront, kTop, kBottom };

  explicit CopyTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  int pattern() const { return static_cast<int>(pattern_); }
  void setPattern(int pattern);
  int countX() const { return grid_.counts[0]; }
  void setCountX(int count) { SetCount(grid_.counts[0], count, 1); }
  int countY() const { return grid_.counts[1]; }
  void setCountY(int count) { SetCount(grid_.counts[1], count, 1); }
  int countZ() const { return grid_.counts[2]; }
  void setCountZ(int count) { SetCount(grid_.counts[2], count, 1); }
  double gapX() const { return grid_.gaps_mm[0]; }
  void setGapX(double millimeters) { SetNumber(grid_.gaps_mm[0], millimeters); }
  double gapY() const { return grid_.gaps_mm[1]; }
  void setGapY(double millimeters) { SetNumber(grid_.gaps_mm[1], millimeters); }
  double gapZ() const { return grid_.gaps_mm[2]; }
  void setGapZ(double millimeters) { SetNumber(grid_.gaps_mm[2], millimeters); }
  int count() const { return circle_.count; }
  void setCount(int count) { SetCount(circle_.count, count, 2); }
  double radius() const { return radius_; }
  void setRadius(double millimeters);
  double sweep() const { return circle_.sweep_degrees; }
  void setSweep(double degrees);
  bool turnsAlong() const { return circle_.turns_along; }
  void setTurnsAlong(bool value);
  int axis() const { return static_cast<int>(axis_); }
  void setAxis(int axis);
  int side() const { return static_cast<int>(side_); }
  void setSide(int side);
  double mirrorGap() const { return mirror_gap_; }
  void setMirrorGap(double millimeters) { SetNumber(mirror_gap_, millimeters); }
  bool isPart() const { return document_ && document_->selected_part().has_value(); }
  bool hasPlace() const { return place_.has_value(); }
  QString problem() const { return problem_; }
  bool canApply() const { return preview_ != nullptr; }

  // Changes the document, as one undo step, and ends. The original and all copies are selected.
  Q_INVOKABLE void apply();
  // Forgets what was clicked, or ends if there is nothing.
  Q_INVOKABLE void back();

  // Whether a click has a meaning.
  bool uses_clicks() const { return is_active_ && pattern_ != Pattern::kRows; }
  // What is under the pointer.
  void Hover(const std::optional<PickHit>& hit);
  void Click(const PickHit& hit);

  // To show in the view.
  const std::optional<Feature>& hovered() const { return hovered_; }
  const std::optional<Feature>& place() const { return place_; }
  // The document with the copies, or null if there is nothing to show.
  const ScenePtr& preview() const { return preview_; }

 signals:
  void documentChanged();
  void changed();

 private:
  // What is copied, in the world.
  struct Original {
    Bounds bounds;
    // The middle of the object, if only a part is copied.
    std::optional<Vec3d> middle_of_object;
  };

  void SetNumber(double& number, double value);
  void SetCount(int& number, int value, int least);
  void SelectionChanged();
  void ForgetClicks();
  std::optional<Feature> FeatureAt(const PickHit& hit);
  void UseWaitingClick();
  std::optional<Original> FindOriginal() const;
  void ChooseRadius();
  std::vector<Matrix4> Changes(const Original& original) const;
  void UpdatePreview();

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  bool is_applying_ = false;
  FeatureCache features_;
  std::optional<PickHit> hovered_hit_;
  std::optional<PickHit> waiting_click_;  // Until the features are ready.
  std::optional<Feature> hovered_;
  std::optional<Feature> place_;
  Pattern pattern_ = Pattern::kRows;
  GridCopies grid_;
  CircleCopies circle_;  // Without its center and axis.
  Axis axis_ = Axis::kZ;
  double radius_ = 0;
  Side side_ = Side::kRight;
  double mirror_gap_ = 5;
  Selection added_;
  ScenePtr preview_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_COPY_TOOL_H_
