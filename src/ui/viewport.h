#ifndef MULCIBER_UI_VIEWPORT_H_
#define MULCIBER_UI_VIEWPORT_H_

#include <QColor>
#include <QPointer>
#include <QQuickRhiItem>
#include <QRectF>
#include <QStringList>
#include <QTimer>
#include <QtQmlIntegration>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

#include "axis_label_model.h"
#include "balance_tool.h"
#include "color_tool.h"
#include "copy_tool.h"
#include "core/document/dimensions.h"
#include "core/view/camera.h"
#include "core/view/handles.h"
#include "core/view/paint_layer.h"
#include "core/view/pick.h"
#include "core/view/view_cube.h"
#include "document_model.h"
#include "edge_tool.h"
#include "extrude_tool.h"
#include "face_select_tool.h"
#include "face_tool.h"
#include "fault_list_model.h"
#include "fit_tool.h"
#include "hollow_tool.h"
#include "measure_tool.h"
#include "mesh_change_tool.h"
#include "mesh_edit_tool.h"
#include "mesh_fault_model.h"
#include "normal_cache.h"
#include "offset_tool.h"
#include "outline_tool.h"
#include "overhang_tool.h"
#include "place_tool.h"
#include "plugin_tool.h"
#include "render/viewport_renderer.h"
#include "repair_scripts.h"
#include "repair_tool.h"
#include "screw_tool.h"
#include "section_view.h"
#include "simplify_tool.h"
#include "smooth_tool.h"
#include "solid_tool.h"
#include "text_tool.h"
#include "thicken_tool.h"
#include "thin_wall_tool.h"
#include "thread_tool.h"
#include "work_plane_tool.h"

namespace mulciber {

// Tells QML tools what Viewport is based on, since Qt doesn't register this type itself.
struct RhiItemForeign {
  Q_GADGET
  QML_FOREIGN(QQuickRhiItem)
  QML_ANONYMOUS
};

// Shows a document in 3D. Draws only when something has changed.
class Viewport : public QQuickRhiItem, public ViewportFrameSource {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  // Shows its result, and the handles of its plane. May be null.
  Q_PROPERTY(
      mulciber::SolidTool* solidTool READ solidTool WRITE setSolidTool NOTIFY solidToolChanged)
  // Leaves out what it says. May be null.
  Q_PROPERTY(mulciber::SectionView* section READ section WRITE setSection NOTIFY sectionChanged)
  // Gets the clicks while it is active. May be null.
  Q_PROPERTY(mulciber::MeasureTool* measureTool READ measureTool WRITE setMeasureTool NOTIFY
                 measureToolChanged)
  Q_PROPERTY(
      mulciber::ScrewTool* screwTool READ screwTool WRITE setScrewTool NOTIFY screwToolChanged)
  Q_PROPERTY(mulciber::CopyTool* copyTool READ copyTool WRITE setCopyTool NOTIFY copyToolChanged)
  Q_PROPERTY(mulciber::WorkPlaneTool* workPlaneTool READ workPlaneTool WRITE setWorkPlaneTool NOTIFY
                 workPlaneToolChanged)
  Q_PROPERTY(mulciber::FitTool* fitTool READ fitTool WRITE setFitTool NOTIFY fitToolChanged)
  Q_PROPERTY(mulciber::ThinWallTool* thinWallTool READ thinWallTool WRITE setThinWallTool NOTIFY
                 thinWallToolChanged)
  Q_PROPERTY(mulciber::OverhangTool* overhangTool READ overhangTool WRITE setOverhangTool NOTIFY
                 overhangToolChanged)
  Q_PROPERTY(mulciber::BalanceTool* balanceTool READ balanceTool WRITE setBalanceTool NOTIFY
                 balanceToolChanged)
  Q_PROPERTY(mulciber::OutlineTool* outlineTool READ outlineTool WRITE setOutlineTool NOTIFY
                 outlineToolChanged)
  Q_PROPERTY(mulciber::TextTool* textTool READ textTool WRITE setTextTool NOTIFY textToolChanged)
  Q_PROPERTY(
      mulciber::HollowTool* hollowTool READ hollowTool WRITE setHollowTool NOTIFY hollowToolChanged)
  Q_PROPERTY(mulciber::SimplifyTool* simplifyTool READ simplifyTool WRITE setSimplifyTool NOTIFY
                 simplifyToolChanged)
  Q_PROPERTY(
      mulciber::SmoothTool* smoothTool READ smoothTool WRITE setSmoothTool NOTIFY smoothToolChanged)
  Q_PROPERTY(
      mulciber::PluginTool* pluginTool READ pluginTool WRITE setPluginTool NOTIFY pluginToolChanged)
  Q_PROPERTY(
      mulciber::ThreadTool* threadTool READ threadTool WRITE setThreadTool NOTIFY threadToolChanged)
  Q_PROPERTY(mulciber::EdgeTool* edgeTool READ edgeTool WRITE setEdgeTool NOTIFY edgeToolChanged)
  Q_PROPERTY(
      mulciber::OffsetTool* offsetTool READ offsetTool WRITE setOffsetTool NOTIFY offsetToolChanged)
  Q_PROPERTY(mulciber::ThickenTool* thickenTool READ thickenTool WRITE setThickenTool NOTIFY
                 thickenToolChanged)
  Q_PROPERTY(mulciber::ExtrudeTool* extrudeTool READ extrudeTool WRITE setExtrudeTool NOTIFY
                 extrudeToolChanged)
  Q_PROPERTY(mulciber::FaceSelectTool* faceSelectTool READ faceSelectTool WRITE setFaceSelectTool
                 NOTIFY faceSelectToolChanged)
  Q_PROPERTY(mulciber::MeshEditTool* meshEditTool READ meshEditTool WRITE setMeshEditTool NOTIFY
                 meshEditToolChanged)
  Q_PROPERTY(mulciber::MeshChangeTool* meshChangeTool READ meshChangeTool WRITE setMeshChangeTool
                 NOTIFY meshChangeToolChanged)
  Q_PROPERTY(mulciber::MeshFaultModel* meshFaults READ meshFaults WRITE setMeshFaults NOTIFY
                 meshFaultsChanged)
  Q_PROPERTY(mulciber::FaceTool* faceTool READ faceTool WRITE setFaceTool NOTIFY faceToolChanged)
  Q_PROPERTY(
      mulciber::ColorTool* colorTool READ colorTool WRITE setColorTool NOTIFY colorToolChanged)
  Q_PROPERTY(
      mulciber::PlaceTool* placeTool READ placeTool WRITE setPlaceTool NOTIFY placeToolChanged)
  // Shows what is being repaired. May be null.
  Q_PROPERTY(
      mulciber::RepairTool* repairTool READ repairTool WRITE setRepairTool NOTIFY repairToolChanged)
  // Where the middle of the measured line is in this item. Negative if there is none.
  Q_PROPERTY(QPointF measureSpot READ measureSpot NOTIFY measureSpotChanged)
  Q_PROPERTY(double azimuth READ azimuth WRITE setAzimuth NOTIFY azimuthChanged)
  // What is written at each plate, and where in this item. Negative places can't be seen.
  Q_PROPERTY(QStringList plateLabels READ plateLabels NOTIFY plateLabelsChanged)
  Q_PROPERTY(QList<QPointF> plateSpots READ plateSpots NOTIFY plateSpotsChanged)
  // The letters and distances on the axes in design.
  Q_PROPERTY(mulciber::AxisLabelModel* axisLabels READ axisLabels CONSTANT)
  // The same for measurements that were kept. Their `axis` is the place in Scene::dimensions.
  Q_PROPERTY(mulciber::AxisLabelModel* dimensionLabels READ dimensionLabels CONSTANT)
  Q_PROPERTY(QColor dimensionColor MEMBER dimension_color_ NOTIFY colorsChanged)
  // Where other items lie on this one, so that they don't hide labels.
  Q_PROPERTY(QList<QRectF> coveredAreas MEMBER covered_areas_ NOTIFY coveredAreasChanged)
  // Numbers of PaintLayer: which painting is shown, and what the document has. That of colors is
  // always there. If the document no longer has what is shown, those are shown.
  Q_PROPERTY(int paintLayer READ paintLayer WRITE setPaintLayer NOTIFY paintLayerChanged)
  Q_PROPERTY(QList<int> paintLayers READ paintLayers NOTIFY paintLayerChanged)
  Q_PROPERTY(QColor unpaintedColor MEMBER unpainted_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor paintedHereColor MEMBER here_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor paintedNotHereColor MEMBER not_here_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor backgroundColor MEMBER background_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor gridColor MEMBER grid_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor objectColor MEMBER object_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor selectionColor MEMBER selection_color_ NOTIFY colorsChanged)
  // Of what cuts the selected object.
  Q_PROPERTY(QColor cutterColor MEMBER cutter_color_ NOTIFY colorsChanged)
  // Of parts that are taken away from the others.
  Q_PROPERTY(QColor negativeColor MEMBER negative_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor edgeColor MEMBER edge_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor holeColor MEMBER hole_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor crowdedEdgeColor MEMBER crowded_edge_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor overhangColor MEMBER overhang_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor crossingColor MEMBER crossing_color_ NOTIFY colorsChanged)
  // Of what is being repaired, and what was changed.
  Q_PROPERTY(QColor repairColor MEMBER repair_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor xAxisColor MEMBER x_axis_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor yAxisColor MEMBER y_axis_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor zAxisColor MEMBER z_axis_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor activeHandleColor MEMBER active_handle_color_ NOTIFY colorsChanged)
  // Which handles the selection has. A number from mulciber::ArrangeTool.
  Q_PROPERTY(int arrangeTool READ arrangeTool WRITE setArrangeTool NOTIFY arrangeToolChanged)
  // Whether dragging a handle for scaling scales all axes.
  Q_PROPERTY(bool proportional MEMBER proportional_ NOTIFY proportionalChanged)
  // What the next click is for, other than selecting. A number from Picking. Escape ends it.
  Q_PROPERTY(int picking READ picking NOTIFY pickingChanged)
  // How far a handle was dragged, such as "12.0 mm". Empty if none is.
  Q_PROPERTY(QString dragText READ dragText NOTIFY dragTextChanged)
  Q_PROPERTY(bool showFaults MEMBER show_faults_ NOTIFY showFaultsChanged)
  // The box that is being dragged to select what is in it. Empty if there is none.
  Q_PROPERTY(QRectF selectionBox READ selectionBox NOTIFY selectionBoxChanged)
  // Around the brush for selecting in a mesh, or for painting. Empty if there is none.
  // The free line that is drawn instead of the box, in points. Often empty.
  Q_PROPERTY(QList<QPointF> lasso READ lasso NOTIFY lassoChanged)
  Q_PROPERTY(QRectF brushCircle READ brushCircle NOTIFY brushCircleChanged)

 public:
  explicit Viewport(QQuickItem* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  SolidTool* solidTool() const { return solid_tool_; }
  void setSolidTool(SolidTool* tool);

  SectionView* section() const { return section_; }
  void setSection(SectionView* section);

  MeasureTool* measureTool() const { return measure_tool_; }
  void setMeasureTool(MeasureTool* tool);
  PlaceTool* placeTool() const { return place_tool_; }
  void setPlaceTool(PlaceTool* tool);
  ScrewTool* screwTool() const { return screw_tool_; }
  void setScrewTool(ScrewTool* tool);
  CopyTool* copyTool() const { return copy_tool_; }
  void setCopyTool(CopyTool* tool);
  WorkPlaneTool* workPlaneTool() const { return work_plane_tool_; }
  void setWorkPlaneTool(WorkPlaneTool* tool);
  FitTool* fitTool() const { return fit_tool_; }
  void setFitTool(FitTool* tool);
  OverhangTool* overhangTool() const { return overhang_tool_; }
  void setOverhangTool(OverhangTool* tool);
  ThinWallTool* thinWallTool() const { return thin_wall_tool_; }
  void setThinWallTool(ThinWallTool* tool);
  BalanceTool* balanceTool() const { return balance_tool_; }
  void setBalanceTool(BalanceTool* tool);
  OutlineTool* outlineTool() const { return outline_tool_; }
  void setOutlineTool(OutlineTool* tool);
  TextTool* textTool() const { return text_tool_; }
  void setTextTool(TextTool* tool);
  HollowTool* hollowTool() const { return hollow_tool_; }
  void setHollowTool(HollowTool* tool);
  PluginTool* pluginTool() const { return plugin_tool_; }
  void setPluginTool(PluginTool* tool);
  SimplifyTool* simplifyTool() const { return simplify_tool_; }
  void setSimplifyTool(SimplifyTool* tool);
  SmoothTool* smoothTool() const { return smooth_tool_; }
  ThreadTool* threadTool() const { return thread_tool_; }
  void setThreadTool(ThreadTool* tool);
  EdgeTool* edgeTool() const { return edge_tool_; }
  void setEdgeTool(EdgeTool* tool);
  OffsetTool* offsetTool() const { return offset_tool_; }
  ThickenTool* thickenTool() const { return thicken_tool_; }
  void setSmoothTool(SmoothTool* tool);
  void setOffsetTool(OffsetTool* tool);
  void setThickenTool(ThickenTool* tool);
  ExtrudeTool* extrudeTool() const { return extrude_tool_; }
  void setExtrudeTool(ExtrudeTool* tool);
  FaceTool* faceTool() const { return face_tool_; }
  void setFaceTool(FaceTool* tool);
  ColorTool* colorTool() const { return color_tool_; }
  void setColorTool(ColorTool* tool);
  FaceSelectTool* faceSelectTool() const { return face_select_tool_; }
  MeshEditTool* meshEditTool() const { return mesh_edit_tool_; }
  void setMeshEditTool(MeshEditTool* tool);
  MeshChangeTool* meshChangeTool() const { return mesh_change_tool_; }
  void setMeshChangeTool(MeshChangeTool* tool);
  MeshFaultModel* meshFaults() const { return mesh_faults_; }
  void setMeshFaults(MeshFaultModel* faults);
  void setFaceSelectTool(FaceSelectTool* tool);
  QPointF measureSpot() const;
  const QStringList& plateLabels() const { return plate_labels_; }
  QList<QPointF> plateSpots() const;
  int paintLayer() const { return static_cast<int>(paint_layer_); }
  // Does nothing if the document has no such painting.
  void setPaintLayer(int layer);
  QList<int> paintLayers() const;
  AxisLabelModel* axisLabels() { return &axis_labels_; }
  AxisLabelModel* dimensionLabels() { return &dimension_labels_; }

  RepairTool* repairTool() const { return repair_tool_; }
  void setRepairTool(RepairTool* tool);
  // RepairTool::startScript(), after ending what else is being done.
  Q_INVOKABLE void repairWith(const mulciber::RepairScripts* scripts, int memory_mib);
  // Moves the view to where a repair changed the shape most.
  Q_INVOKABLE void zoomToRepairChange();
  // Opens the selected outline in its tool.
  Q_INVOKABLE void editOutline();

  // Which side the camera is on, in degrees around the vertical axis.
  double azimuth() const { return camera_.azimuth_degrees; }
  void setAzimuth(double degrees);

  // For the view cube.
  const Camera& camera() const { return camera_; }
  // What the camera turns around now if it isn't told by a pointer in the view.
  Vec3d OrbitCenterNow();
  void Orbit(double azimuth_change_degrees, double elevation_change_degrees, const Vec3d& center);
  void TurnTo(const CubeSpot& spot, const Vec3d& center);

  // Moves the camera so that all objects are visible, or the plate if there are none.
  Q_INVOKABLE void zoomToFit();
  // The place in the world for something that is dropped here: what is under the pointer if that is
  // a plate, or else in the middle of the view.
  Q_INVOKABLE QPointF spotAt(const QPointF& position) const;

  // Moves the camera to where the tool for meshes can't do something, if that is marked.
  Q_INVOKABLE void zoomToMeshProblem();
  // The same for what gets a thickness.
  Q_INVOKABLE void zoomToThickenPlaces();
  // Moves the camera to a row of `faults`, if it is in one place.
  Q_INVOKABLE void zoomToFault(const mulciber::FaultListModel* faults, int row);

  int arrangeTool() const { return static_cast<int>(tool_); }
  void setArrangeTool(int tool);
  int picking() const { return static_cast<int>(picking_); }
  QString dragText() const { return drag_text_; }

  // Where the middle of a handle is in this item, for tests. `handle` is a number from
  // mulciber::Handle. Empty if it isn't shown.
  Q_INVOKABLE QPointF handlePosition(int handle) const;

  QRectF selectionBox() const { return selection_box_; }
  const QList<QPointF>& lasso() const { return lasso_; }
  QRectF brushCircle() const { return brush_circle_; }

  // Does an action from Controls::viewActions.
  Q_INVOKABLE void trigger(const QString& action);
  // Whether an action does anything in a sample: only what moves the view, selects or moves
  // objects, and neither changes settings nor what was copied.
  Q_INVOKABLE static bool worksOnSample(const QString& action);

  ViewportFrame frame() const override;

 signals:
  void documentChanged();
  void solidToolChanged();
  void sectionChanged();
  void measureToolChanged();
  void placeToolChanged();
  void screwToolChanged();
  void faceToolChanged();
  void colorToolChanged();
  void faceSelectToolChanged();
  void meshEditToolChanged();
  void meshChangeToolChanged();
  void meshFaultsChanged();
  void copyToolChanged();
  void workPlaneToolChanged();
  void textToolChanged();
  void outlineToolChanged();
  void hollowToolChanged();
  void simplifyToolChanged();
  void pluginToolChanged();
  void smoothToolChanged();
  void threadToolChanged();
  void edgeToolChanged();
  void offsetToolChanged();
  void thickenToolChanged();
  void extrudeToolChanged();
  void fitToolChanged();
  void balanceToolChanged();
  void overhangToolChanged();
  void thinWallToolChanged();
  void repairToolChanged();
  void measureSpotChanged();
  void plateLabelsChanged();
  void plateSpotsChanged();
  void coveredAreasChanged();
  void paintLayerChanged();
  void azimuthChanged();
  void cameraChanged();
  void colorsChanged();
  void showFaultsChanged();
  void selectionBoxChanged();
  void lassoChanged();
  void brushCircleChanged();
  void arrangeToolChanged();
  void proportionalChanged();
  void dragTextChanged();
  void pickingChanged();
  // The user wants to give the selected object another name, which is done elsewhere.
  void renameRequested();
  // A click started an action that isn't for the viewport.
  void windowActionRequested(const QString& action);

 protected:
  QQuickRhiItemRenderer* createRenderer() override;
  void itemChange(ItemChange change, const ItemChangeData& value) override;
  bool event(QEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void mouseUngrabEvent() override;
  void wheelEvent(QWheelEvent* event) override;
  void hoverMoveEvent(QHoverEvent* event) override;
  void hoverLeaveEvent(QHoverEvent* event) override;

 private:
  // A button that is down. It is a click until the pointer has moved far enough.
  struct Press {
    Qt::MouseButton button = Qt::NoButton;
    Qt::KeyboardModifiers held_keys;
    QPointF start;
    QPointF position;
    std::string_view drag_action;  // Empty if there is none.
    std::optional<Handle> handle;  // That was pressed.
    bool is_drag = false;
    bool is_sweep = false;    // Of the brush for selecting in a mesh.
    bool is_stroke = false;   // Of the brush for painting.
    bool is_outline = false;  // Draws, or moves what was drawn.
    bool is_double_click = false;
  };

  // The numbers are used in QML.
  enum class Picking { kNone, kFace, kPivot, kOrigin };
  void SetPicking(Picking picking);
  // A drag selects with the brush.
  bool IsBrushing() const;
  // A drag paints with the brush.
  bool IsPainting() const;
  double BrushWidth(const QPointF& position);  // In the view. 0 if there is none.
  void ChangeBrushSize(double factor);
  void PaintAlong(const QPointF& from, const QPointF& to);
  void MoveBrush(const std::optional<QPointF>& position);
  // Uses a click for what picking_ says. Nothing happens if there is nothing at that place.
  void PickAt(const QPointF& position);

  ViewSize Size() const;
  // What the tool changes each selected object in. There must be a document.
  Frames ToolFrames() const;
  // Whether the selection is being merged, cut or split.
  bool IsCombining() const { return solid_tool_ && solid_tool_->is_active(); }
  // Whether openings can be clicked, to join them.
  bool IsPairing() const { return IsCombining() && solid_tool_->join_edges().are_openings; }
  void AddJoinEdges(ViewportFrame& frame) const;
  // The number of the opening whose edge is there.
  std::optional<std::size_t> OpeningUnder(const QPointF& position) const;
  void HoverOpening(const std::optional<QPointF>& position);
  // What the handles belong to, if that is a plane.
  enum class PlaneUse { kNone, kSplit, kSection };
  PlaneUse plane_use() const;
  bool HasPlane() const { return plane_use() != PlaneUse::kNone; }
  Matrix4 PlaneFrame() const;
  void SetPlaneFrame(const Matrix4& frame);
  // The nearest thing that can be seen.
  std::optional<PickHit> PickFrom(const Ray& ray) const;
  bool IsMeasuring() const { return measure_tool_ && measure_tool_->isActive(); }
  bool IsPlacing() const { return place_tool_ && place_tool_->isActive(); }
  bool IsMakingScrewHoles() const { return screw_tool_ && screw_tool_->isActive(); }
  bool IsCopying() const { return copy_tool_ && copy_tool_->isActive(); }
  bool IsPlacingText() const { return text_tool_ && text_tool_->isActive(); }
  bool IsHollowing() const { return hollow_tool_ && hollow_tool_->isActive(); }
  bool IsOutlining() const { return outline_tool_ && outline_tool_->isActive(); }
  // Where a place in the view is on the plane that is drawn on. Nothing beside it.
  std::optional<OutlineTool::Pointer> PointerOnOutline(const QPointF& position,
                                                       Qt::KeyboardModifiers held) const;
  void LookAtOutline();
  void AddOutline(ViewportFrame& frame) const;
  bool IsUsingPlugin() const { return plugin_tool_ && plugin_tool_->isActive(); }
  bool IsSimplifying() const { return simplify_tool_ && simplify_tool_->isActive(); }
  bool IsSmoothing() const { return smooth_tool_ && smooth_tool_->isActive(); }
  bool IsMakingThreads() const { return thread_tool_ && thread_tool_->isActive(); }
  bool IsRoundingEdges() const { return edge_tool_ && edge_tool_->isActive(); }
  bool IsOffsetting() const { return offset_tool_ && offset_tool_->isActive(); }
  bool IsThickening() const { return thicken_tool_ && thicken_tool_->isActive(); }
  bool IsExtruding() const { return extrude_tool_ && extrude_tool_->isActive(); }
  bool IsChoosingPlane() const { return work_plane_tool_ && work_plane_tool_->isActive(); }
  bool IsMovingFace() const { return face_tool_ && face_tool_->isActive(); }
  bool IsColoring() const { return color_tool_ && color_tool_->isActive(); }
  bool IsSelectingFaces() const { return face_select_tool_ && face_select_tool_->isActive(); }
  // Also while the user is still choosing the part.
  // Something selected in a mesh has handles.
  bool IsChangingMesh() const {
    return IsEditingMesh() && mesh_change_tool_ && mesh_change_tool_->HasHandles();
  }
  bool IsEditingMesh() const { return mesh_edit_tool_ && mesh_edit_tool_->isActive(); }
  // Does what an action means for the mesh. False if it means the same as otherwise.
  bool EditMesh(std::string_view action);
  void SelectInBox(const ViewBox& box);
  std::vector<HandleLine> MeshHandles() const;
  void MoveMeshHandle(HandleDrag moved, const QPointF& position, Snapping snapping);
  void ClickMesh(const std::optional<PickHit>& hit, bool toggles);
  void HoverMesh(const QPointF& position);
  void ShowDragText(const HandleDrag& moved);
  void MoveFaceHandle(HandleDrag moved, const QPointF& position, Snapping snapping);
  // Clicks choose places, and there is nothing to drag.
  bool IsPointing() const {
    return IsMeasuring() || IsPlacing() || IsMakingScrewHoles() || IsMovingFace() || IsColoring() ||
           IsCopying() || IsChoosingPlane() || IsPlacingText() || IsHollowing() ||
           IsSimplifying() || IsSmoothing() || IsExtruding() || IsSelectingFaces() ||
           IsEditingMesh() || IsUsingPlugin() || IsOutlining() || IsOffsetting() ||
           IsThickening() || IsRoundingEdges() || IsMakingThreads();
  }
  // Starts a tool of a plugin, or ends it.
  void SwitchPluginTool(const QString& action);
  // Ends all tools for which clicks choose places.
  void StopPointing();
  // For the action of such a tool: ends it, or ends all others and starts it.
  template <typename Tool>
  void SwitchPointing(Tool* tool);
  bool IsRepairing() const { return repair_tool_ && repair_tool_->is_active(); }
  void AddRepair(ViewportFrame& frame) const;
  void EndOtherTools();
  void AddMeshEditing(ViewportFrame& frame) const;
  // Boxes around what can't be printed where it is.
  void AddPlateFaults(ViewportFrame& frame) const;
  void UpdatePlateLabels();
  void UpdatePaintLayers();
  void UpdateAxisLabels();
  void UpdateDimensionLabels();
  // Nothing if one of its objects isn't shown.
  std::optional<DimensionLine> ShownLine(const Scene& scene, const Dimension& dimension) const;
  void AddDimensions(ViewportFrame& frame) const;
  // Between the lines of the grid that is shown, which in design may depend on the zoom.
  double GridStepNow() const;
  // The work plane, or else the ground.
  Matrix4 GridFrame() const;
  bool ShowsEndlessGrid() const;
  std::optional<Snapping::Grid> GridToSnapTo() const;
  // For the drag that begins. Large models take a moment, during which nothing snaps to others.
  void FindLevelsToSnapTo();
  std::optional<Snapping::Others> ObjectsToSnapTo() const;
  // Shows what the drag snapped to.
  void AddSnaps(ViewportFrame& frame) const;
  // What the tools show that stay on while objects are moved.
  void AddChecks(ViewportFrame& frame) const;
  // The corner of the triangle that was hit if that is under the pointer too.
  Vec3d PreciseSpot(const PickHit& hit) const;
  void AddMeasuring(ViewportFrame& frame) const;
  void AddPlacing(ViewportFrame& frame) const;
  void AddFeature(ViewportFrame& frame, const Feature& feature, const QColor& color) const;
  // Shows what a click at the pointer would measure or place.
  void HoverForTool();
  // How far from a point of the model something is that is still under the pointer.
  double ReachAt(const Vec3d& point) const;
  void UpdateCursor();
  // Of the surfaces that a split makes, or nothing if they are as the object.
  std::optional<QColor> InsideColor() const;
  void AddCombining(ViewportFrame& frame) const;
  void MovePlane(const HandleDrag& moved);
  // Of the selection, or of the plane. Empty if there is neither.
  std::vector<HandleLine> Handles() const;
  std::optional<Handle> HandleUnder(const QPointF& position) const;
  void SetHovered(std::optional<Handle> handle);
  void StartHandleDrag(Handle handle, const QPointF& position);
  void MoveHandle(const QPointF& position, Qt::KeyboardModifiers held);
  void UpdateHandleFrame();
  // Applies what was dragged, as one undo step.
  void FinishHandleDrag();
  // Goes back to how it was. The rest of the drag does nothing.
  void CancelHandleDrag();
  void SetDragText(const QString& text);
  // Does an action that changes the selected objects. False if `action` is another one.
  bool Arrange(std::string_view action);
  void Nudge(double right, double back, double up, bool is_small);

  double AspectRatio() const;
  // Where something looks down at the height of the plates or the ground, or the target if it
  // doesn't.
  Vec3d OnPlateHeight(double x, double y) const;
  // The same for the middle of the view.
  Vec3d MiddleOnPlate() const;
  // The point of the model at this place in the item, or the one at the depth of the target.
  Vec3d PointAt(const QPointF& position) const;
  // PointAt(), remembered while the pointer stays there, since looking for it takes time.
  Vec3d AnchorAt(const QPointF& position);
  // What an action turns around or moves with. For orbiting, the user chooses (VI10).
  Vec3d AnchorFor(std::string_view action, const QPointF& position);
  // True for a part that isn't printed.
  bool IsHelper(const PickHit& hit) const;
  void Click(const Press& press);
  void SetSelectionBox(const QRectF& box);
  // Goes on with the line from `start`, or starts it.
  void DrawLasso(const QPointF& start, const QPointF& position);
  void ForgetLasso();
  void SelectInLasso();
  void FitTo(const Bounds& bounds);
  // With some of what is around it, so that it can be recognized.
  void FitAround(const Bounds& bounds);
  // Shows what is selected in the mesh. Turns the view if that would be behind the surface.
  void ShowMeshFault(const Vec3d& facing);
  void StepToFault(int count);
  // Tells the document once the next picture is on the screen.
  void LogWhenShown();
  Ray RayAt(const QPointF& position) const;
  // What the camera turns around when no pointer is used.
  Vec3d MiddleOfView() const;
  // Movement of a pointer or a wheel, which the user may have reversed.
  void MoveByPointer(std::string_view action, const QPointF& change, const Vec3d& anchor);
  void Move(std::string_view action, const QPointF& distance, const Vec3d& anchor);
  // Zooms by `factor`, faster or slower if the user chose that.
  void Zoom(double factor, const Vec3d& anchor);
  void CameraChanged();
  void SettingsChanged();
  // Of what is shown now, right before it is drawn.
  void UpdateNormals();
  ScenePtr ShownScene() const;

  QPointer<DocumentModel> document_;
  QPointer<SolidTool> solid_tool_;
  std::optional<std::size_t> hovered_opening_;
  QPointer<SectionView> section_;
  QPointer<MeasureTool> measure_tool_;
  QPointer<PlaceTool> place_tool_;
  QPointer<ScrewTool> screw_tool_;
  QPointer<FaceTool> face_tool_;
  QPointer<ColorTool> color_tool_;
  QPointer<FaceSelectTool> face_select_tool_;
  QPointer<MeshEditTool> mesh_edit_tool_;
  QPointer<MeshChangeTool> mesh_change_tool_;
  QPointer<MeshFaultModel> mesh_faults_;
  QPointer<CopyTool> copy_tool_;
  QPointer<WorkPlaneTool> work_plane_tool_;
  QPointer<TextTool> text_tool_;
  QPointer<OutlineTool> outline_tool_;
  QPointer<HollowTool> hollow_tool_;
  QPointer<SimplifyTool> simplify_tool_;
  QPointer<PluginTool> plugin_tool_;
  QPointer<SmoothTool> smooth_tool_;
  QPointer<ThreadTool> thread_tool_;
  QPointer<EdgeTool> edge_tool_;
  QPointer<OffsetTool> offset_tool_;
  QPointer<ThickenTool> thicken_tool_;
  QPointer<ExtrudeTool> extrude_tool_;
  QPointer<FitTool> fit_tool_;
  QPointer<BalanceTool> balance_tool_;
  QPointer<OverhangTool> overhang_tool_;
  QPointer<ThinWallTool> thin_wall_tool_;
  Matrix4 mesh_drag_start_;  // The frame of its handles when one was taken.
  double mesh_distance_start_ = 0;
  double face_drag_start_ = 0;  // How far the face was moved when its arrow was taken.
  QPointer<RepairTool> repair_tool_;
  QTimer hover_timer_;
  std::optional<QPointF> hover_position_;
  Camera camera_;
  std::optional<Press> press_;
  QRectF selection_box_;
  QList<QPointF> lasso_;
  QRectF brush_circle_;
  double paint_width_ = 0;  // Of the brush for painting, where it was over something last.
  std::optional<QPointF> brush_position_;  // Of the pointer, if it is over the view.
  QMetaObject::Connection shown_connection_;
  Vec3d anchor_;
  std::optional<QPointF> anchor_position_;  // Nothing if anchor_ is out of date.
  QColor background_color_ = Qt::white;
  QColor grid_color_ = Qt::gray;
  QStringList plate_labels_;
  AxisLabelModel axis_labels_;
  AxisLabelModel dimension_labels_;
  QColor dimension_color_ = Qt::black;
  QList<QRectF> covered_areas_;
  QColor object_color_ = Qt::lightGray;
  QColor unpainted_color_ = Qt::lightGray;
  QColor here_color_ = Qt::blue;
  QColor not_here_color_ = Qt::red;
  PaintLayer paint_layer_ = PaintLayer::kColors;
  std::set<PaintLayer> paint_layers_ = {PaintLayer::kColors};
  QColor selection_color_ = Qt::blue;
  QColor cutter_color_ = Qt::darkRed;
  QColor negative_color_ = Qt::darkRed;
  QColor edge_color_ = Qt::black;
  QColor hole_color_ = Qt::red;
  QColor crowded_edge_color_ = Qt::magenta;
  QColor crossing_color_ = Qt::cyan;
  QColor overhang_color_ = Qt::magenta;
  QColor repair_color_ = Qt::darkGreen;
  QColor x_axis_color_ = Qt::red;
  QColor y_axis_color_ = Qt::green;
  QColor z_axis_color_ = Qt::blue;
  QColor active_handle_color_ = Qt::black;
  bool show_faults_ = true;
  ArrangeTool tool_ = ArrangeTool::kMove;
  bool proportional_ = true;
  std::optional<Handle> hovered_;
  Picking picking_ = Picking::kNone;
  std::optional<Matrix4> handle_frame_;  // Where the handles are. Nothing if there are none.
  std::optional<HandleDrag> handle_drag_;
  // Of the other objects while something is moved. Null until they are found.
  std::shared_ptr<const SnapLevels> snap_levels_;
  int drag_number_ = 0;  // So that levels for an earlier drag aren't used.
  Frames drag_frames_;   // Of what is being dragged.
  Matrix4 drag_plane_;   // Where the plane was, if that is what is being dragged.
  NormalCache normal_cache_;
  QMetaObject::Connection before_drawing_;
  ScenePtr preview_;  // Shown in place of the document while a handle is dragged. May be null.
  QString drag_text_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_VIEWPORT_H_
