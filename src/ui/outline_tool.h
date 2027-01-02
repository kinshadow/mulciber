#ifndef MULCIBER_UI_OUTLINE_TOOL_H_
#define MULCIBER_UI_OUTLINE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "core/geometry/flat_outline.h"
#include "core/geometry/mesh_features.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Draws flat shapes and makes a solid of them (DT12): first on the ground, the work plane or a flat
// face, and then raised, cut in or turned around an axis. A drawing on a face becomes a part of
// that object, and anything else an object of its own. Both can be changed later.
class OutlineTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // Whether the next click chooses the face to draw on.
  Q_PROPERTY(bool isChoosingFace READ isChoosingFace WRITE setChoosingFace NOTIFY changed)
  Q_PROPERTY(bool isOnFace READ isOnFace NOTIFY changed)
  // Whether an outline that was there before is changed.
  Q_PROPERTY(bool isEditing READ isEditing NOTIFY changed)
  // Whether the drawing is done, and the solid is shown.
  Q_PROPERTY(bool isMaking READ isMaking WRITE setMaking NOTIFY changed)
  // A Pen.
  Q_PROPERTY(int pen READ pen WRITE setPen NOTIFY changed)
  Q_PROPERTY(bool isDrawing READ isDrawing NOTIFY changed)  // A shape that isn't finished.
  // The size of what is being drawn: width and height, diameter, length and angle in degrees, or
  // the radius of an arc. The second is 0 if there is none.
  Q_PROPERTY(int drawnKind READ drawnKind NOTIFY changed)  // A Drawn.
  Q_PROPERTY(double drawnSize READ drawnSize NOTIFY changed)
  Q_PROPERTY(double drawnSecondSize READ drawnSecondSize NOTIFY changed)
  Q_PROPERTY(bool hasShapes READ hasShapes NOTIFY changed)
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
  Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)

  // The selected shape, as a Shape. Lengths are in millimeters.
  Q_PROPERTY(int shape READ shape NOTIFY changed)
  // The lower left of a rectangle, the middle of a circle, or the chosen corner of a path.
  Q_PROPERTY(double x READ x WRITE setX NOTIFY changed)
  Q_PROPERTY(double y READ y WRITE setY NOTIFY changed)
  // The diameter of a circle.
  Q_PROPERTY(double width READ width WRITE setWidth NOTIFY changed)
  Q_PROPERTY(double height READ height WRITE setHeight NOTIFY changed)
  Q_PROPERTY(double corner READ corner WRITE setCorner NOTIFY changed)
  // Of the line or arc of a path that ends at the chosen corner.
  Q_PROPERTY(bool hasStep READ hasStep NOTIFY changed)
  Q_PROPERTY(double length READ length WRITE setLength NOTIFY changed)
  Q_PROPERTY(double angle READ angle WRITE setAngle NOTIFY changed)
  Q_PROPERTY(double radius READ radius WRITE setRadius NOTIFY changed)  // 0 if it is straight.
  Q_PROPERTY(bool isHole READ isHole WRITE setHole NOTIFY changed)

  // An OutlineUse.
  Q_PROPERTY(int use READ use WRITE setUse NOTIFY changed)
  Q_PROPERTY(double depth READ depth WRITE setDepth NOTIFY changed)
  Q_PROPERTY(double turn READ turn WRITE setTurn NOTIFY changed)
  Q_PROPERTY(bool isAxisLevel READ isAxisLevel WRITE setAxisLevel NOTIFY changed)
  Q_PROPERTY(double axis READ axis WRITE setAxis NOTIFY changed)
  // Whether what is turned is taken away from the object.
  Q_PROPERTY(bool turnCuts READ turnCuts WRITE setTurnCuts NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)
  // Why something didn't work. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)

 public:
  // NOLINTBEGIN(readability-identifier-naming)
  enum Pen { Select, Line, Arc, Rectangle, Circle };
  Q_ENUM(Pen)
  enum Shape { NoShape = -1, RectangleShape, CircleShape, PathShape };
  Q_ENUM(Shape)
  enum Use { Raise, Cut, Turn };
  Q_ENUM(Use)
  enum Drawn { Nothing, DrawnRectangle, DrawnCircle, DrawnLine, DrawnArc };
  Q_ENUM(Drawn)
  // NOLINTEND(readability-identifier-naming)

  explicit OutlineTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  // Starts on the work plane, or else on the ground.
  void setActive(bool active);
  bool isChoosingFace() const { return is_choosing_face_; }
  void setChoosingFace(bool value);
  bool isOnFace() const { return outline_.is_on_face; }
  bool isEditing() const { return part_.has_value(); }
  bool isMaking() const { return is_making_; }
  void setMaking(bool value);
  int pen() const { return pen_; }
  void setPen(int pen);
  bool isDrawing() const { return drawn_.has_value(); }
  int drawnKind() const;
  double drawnSize() const;
  double drawnSecondSize() const;
  bool hasShapes() const { return !outline_.shapes.empty(); }
  bool canUndo() const { return is_active_ && !is_making_ && (drawn_ || !undo_.empty()); }
  bool canRedo() const { return is_active_ && !is_making_ && !redo_.empty(); }

  int shape() const;
  double x() const;
  void setX(double value);
  double y() const;
  void setY(double value);
  double width() const;
  void setWidth(double value);
  double height() const;
  void setHeight(double value);
  double corner() const;
  void setCorner(double value);
  bool hasStep() const;
  double length() const;
  void setLength(double value);
  double angle() const;
  void setAngle(double degrees);
  double radius() const;
  void setRadius(double value);
  bool isHole() const;
  void setHole(bool value);

  int use() const { return static_cast<int>(outline_.use); }
  void setUse(int use);
  double depth() const { return outline_.depth_mm; }
  void setDepth(double value) { SetNumber(outline_.depth_mm, value); }
  double turn() const { return outline_.turn_degrees; }
  void setTurn(double degrees) { SetNumber(outline_.turn_degrees, degrees); }
  bool isAxisLevel() const { return outline_.is_axis_level; }
  void setAxisLevel(bool value);
  double axis() const { return outline_.axis_mm; }
  void setAxis(double value) { SetNumber(outline_.axis_mm, value); }
  bool turnCuts() const { return turn_cuts_; }
  void setTurnCuts(bool value);
  bool canApply() const { return preview_ != nullptr; }
  QString problem() const { return problem_; }

  // Opens the selected outline, to change it.
  Q_INVOKABLE void edit();
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();
  Q_INVOKABLE void removeSelected();
  // Closes a path that is being drawn with a straight line.
  Q_INVOKABLE void finishPath();
  Q_INVOKABLE void apply();
  // One step back: what is being drawn, the selection, the solid, and at last the tool. A drawing
  // isn't thrown away like that.
  void back();

  // From the plane to the world.
  const Matrix4& frame() const { return frame_; }
  // What there is to draw on or to look at, in the world.
  Bounds BoundsToShow() const;
  // Where the pointer is on the plane. With a step above 0, places between snap to multiples of
  // it. What is nearer than `reach_mm` to a corner is meant to be there.
  struct Pointer {
    FlatPoint place;
    double reach_mm = 1;
    double step_mm = 0;
    bool snaps = true;
  };
  void Hover(const std::optional<Pointer>& pointer);
  // True if the button does something here until it is released.
  bool Press(const Pointer& pointer);
  void Release(const Pointer& pointer);
  void EndDrag();
  void HoverFace(const std::optional<PickHit>& hit);
  void ClickFace(const PickHit& hit);

  // To show, in the world.
  using Lines = std::vector<std::array<Vec3d, 2>>;
  const std::optional<Feature>& hovered_face() const { return hovered_face_; }
  Lines lines() const;           // Of all shapes that aren't selected.
  Lines selected_lines() const;  // And of what is being drawn.
  Lines axis_line() const;       // Empty if nothing is turned.
  std::vector<Vec3d> corners() const;
  std::optional<Vec3d> pointer_place() const;  // Where a click would be.
  const std::shared_ptr<const std::vector<Facet>>& area() const { return area_; }
  // The scene with the solid, or without it while it is drawn again. Null if nothing is different.
  const ScenePtr& scene() const { return preview_ ? preview_ : without_; }

 signals:
  void documentChanged();
  void changed();
  // To see the plane straight on, or the solid at an angle.
  void lookRequested();

 private:
  struct Drag {
    std::size_t corner = 0;
    bool is_corner = false;
    FlatShape shape;  // Before it.
    FlatPoint start;
    bool has_moved = false;
  };

  void Start(const Matrix4& frame, std::optional<InstanceId> copy);
  void Forget();
  void ForgetDrawing();
  FlatPoint Snapped(const Pointer& pointer) const;
  void DrawAt(const FlatPoint& place, double reach_mm);
  void FinishShape(FlatShape shape);
  // One step for undoing.
  void Keep();
  const FlatShape* Chosen() const;
  // What is being drawn, with the pointer as its next point.
  FlatShape DrawnNow() const;
  // Changes the selected shape, and corrects it.
  template <typename Change>
  void ChangeShape(const Change& change);
  // The step of a path that ends at the chosen corner, and where it starts.
  struct Step {
    std::size_t number = 0;
    FlatPoint from;
    FlatStep step;
  };
  std::optional<Step> ChosenStep() const;
  void SetStepEnd(double length, double degrees);
  void SetNumber(double& number, double value);
  void UseWaitingClick();
  void Changed();
  void MakePreview();
  std::optional<Bounds> MadeBounds() const;  // In the world. Nothing without a preview.
  Vec3d ToWorld(const FlatPoint& point) const;
  void AddLines(Lines& to, const FlatShape& shape, bool is_open) const;

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  bool is_choosing_face_ = false;
  bool is_making_ = false;
  int pen_ = Rectangle;
  Matrix4 frame_;
  std::optional<InstanceId> copy_;   // What the drawing is a part of.
  std::optional<std::size_t> part_;  // That is changed.
  FlatOutline outline_;
  bool turn_cuts_ = false;
  Bounds face_bounds_;             // On the plane, if it is a face.
  std::vector<FlatPoint> guides_;  // Corners of the face.

  std::optional<std::size_t> selected_;
  std::size_t chosen_corner_ = 0;
  // While it is drawn. The last step of a path isn't a part of this yet.
  std::optional<FlatShape> drawn_;
  bool is_bending_ = false;        // The next click says where the arc goes through.
  bool was_just_started_ = false;  // With the button that is still down.
  std::optional<FlatPoint> pointer_;
  std::optional<Drag> drag_;
  std::vector<std::vector<FlatShape>> undo_;
  std::vector<std::vector<FlatShape>> redo_;

  FeatureCache features_;
  std::optional<PickHit> waiting_click_;  // Until the features are ready.
  std::optional<PickHit> hovered_hit_;
  std::optional<Feature> hovered_face_;
  std::shared_ptr<const std::vector<Facet>> area_;
  ScenePtr preview_;
  ScenePtr without_;
  InstanceId made_;  // In the preview.
  std::size_t made_part_ = 0;
  Matrix4 made_world_;  // Of an object of its own.
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_OUTLINE_TOOL_H_
