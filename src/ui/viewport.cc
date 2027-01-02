#include "viewport.h"

#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QQuickWindow>
#include <QStyleHints>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>

#include "background.h"
#include "controls.h"
#include "core/document/organize.h"
#include "core/document/part_edit.h"
#include "core/view/ground.h"
#include "scroll_input.h"
#include "user_settings.h"

namespace mulciber {
namespace {

// A drag across the whole height of the view.
constexpr double kDegreesPerHeight = 240;

// For keys: a part of the height of the view, or degrees.
constexpr double kPanStep = 0.05;
constexpr double kOrbitStep = 15;
constexpr double kZoomStep = 1.2;
constexpr double kBrushStep = 1.2;

constexpr double kUsualAspectRatio = 1.5;

struct StandardView {
  std::string_view action;
  double azimuth;
  double elevation;
};
constexpr std::array kStandardViews = {
    StandardView{action::kFront, 0, 0},          StandardView{action::kBack, 180, 0},
    StandardView{action::kRight, 90, 0},         StandardView{action::kLeft, -90, 0},
    StandardView{action::kTop, 0, 90},           StandardView{action::kBottom, 0, -90},
    StandardView{action::kIsometric, 45, 35.264}};

constexpr std::array<std::pair<std::string_view, ViewStyle>, 4> kStyles = {
    {{action::kShaded, ViewStyle::kShaded},
     {action::kEdges, ViewStyle::kEdges},
     {action::kWireframe, ViewStyle::kWireframe},
     {action::kXray, ViewStyle::kXray}}};

constexpr std::array<std::pair<std::string_view, ArrangeTool>, 3> kTools = {
    {{action::kMoveTool, ArrangeTool::kMove},
     {action::kRotateTool, ArrangeTool::kRotate},
     {action::kScaleTool, ArrangeTool::kScale}}};

struct NudgeAction {
  std::string_view action;
  std::string_view small_action;
  double right;
  double back;
  double up;
};
constexpr std::array kNudges = {
    NudgeAction{action::kNudgeLeft, action::kNudgeLeftSmall, -1, 0, 0},
    NudgeAction{action::kNudgeRight, action::kNudgeRightSmall, 1, 0, 0},
    NudgeAction{action::kNudgeBack, action::kNudgeBackSmall, 0, 1, 0},
    NudgeAction{action::kNudgeFront, action::kNudgeFrontSmall, 0, -1, 0},
    NudgeAction{action::kNudgeUp, action::kNudgeUpSmall, 0, 0, 1},
    NudgeAction{action::kNudgeDown, action::kNudgeDownSmall, 0, 0, -1}};

constexpr std::array kPansInstead = {std::pair(action::kNudgeLeft, action::kPanLeft),
                                     std::pair(action::kNudgeRight, action::kPanRight),
                                     std::pair(action::kNudgeBack, action::kPanUp),
                                     std::pair(action::kNudgeFront, action::kPanDown)};

const ControlSettings& ControlOptions() { return UserSettings::Instance().settings().controls; }

// The lines between points, and back to the first.
std::vector<std::array<Vec3d, 2>> ClosedLine(std::span<const Vec3d> points) {
  std::vector<std::array<Vec3d, 2>> result;
  for (std::size_t i = 0; i < points.size(); ++i) {
    result.push_back({points[i], points[(i + 1) % points.size()]});
  }
  return result;
}

// Turns zooming in into zooming out, and back.
double Reversed(bool reversed, double factor) { return reversed ? 1 / factor : factor; }

}  // namespace

Viewport::Viewport(QQuickItem* parent) : QQuickRhiItem(parent) {
  camera_.FitTo(Scene().PlateBounds(), kUsualAspectRatio);
  setSampleCount(4);
  setAcceptedMouseButtons(Qt::AllButtons);
  setAcceptHoverEvents(true);
  connect(this, &Viewport::colorsChanged, this, &QQuickItem::update);
  connect(this, &Viewport::showFaultsChanged, this, &QQuickItem::update);
  connect(this, &Viewport::arrangeToolChanged, this, &QQuickItem::update);
  connect(this, &QQuickItem::widthChanged, this, &Viewport::measureSpotChanged);
  connect(this, &QQuickItem::heightChanged, this, &Viewport::measureSpotChanged);
  connect(this, &QQuickItem::widthChanged, this, &Viewport::plateSpotsChanged);
  connect(this, &QQuickItem::heightChanged, this, &Viewport::plateSpotsChanged);
  connect(this, &Viewport::cameraChanged, this, &Viewport::plateSpotsChanged);
  connect(this, &Viewport::plateSpotsChanged, this, &Viewport::UpdateAxisLabels);
  connect(this, &Viewport::coveredAreasChanged, this, &Viewport::UpdateAxisLabels);
  connect(this, &Viewport::plateSpotsChanged, this, &Viewport::UpdateDimensionLabels);
  constexpr int kRestMs = 40;
  hover_timer_.setInterval(kRestMs);
  hover_timer_.setSingleShot(true);
  connect(&hover_timer_, &QTimer::timeout, this, &Viewport::HoverForTool);
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &Viewport::SettingsChanged);
  SettingsChanged();
  connect(&normal_cache_, &NormalCache::ready, this, &QQuickItem::update);
}

// Not connected to windowChanged(), which also comes while this is being destroyed.
void Viewport::itemChange(ItemChange change, const ItemChangeData& value) {
  if (change == ItemSceneChange) {
    disconnect(before_drawing_);
    if (value.window != nullptr) {
      before_drawing_ =
          connect(value.window, &QQuickWindow::afterAnimating, this, &Viewport::UpdateNormals);
    }
  }
  QQuickRhiItem::itemChange(change, value);
}

void Viewport::UpdateNormals() {
  if (UserSettings::Instance().smoothShading()) {
    normal_cache_.Update(ShownScene());
  } else {
    normal_cache_.Clear();
  }
}

ScenePtr Viewport::ShownScene() const {
  if (preview_) {
    return preview_;
  }
  return document_ ? document_->scene() : std::make_shared<const Scene>();
}

void Viewport::SettingsChanged() {
  camera_.projection = UserSettings::Instance().settings().projection;
  anchor_position_.reset();
  UpdatePlateLabels();
  UpdateNormals();
  update();
}

void Viewport::UpdatePlateLabels() {
  const Settings& settings = UserSettings::Instance().settings();
  QStringList labels;
  const Scene scene = document_ ? *document_->scene() : Scene();
  for (std::size_t i = 0; i < scene.plates.size() && !DocumentModel::IsDesign(); ++i) {
    QStringList words;
    const QString name = QString::fromStdString(scene.plates[i].name);
    if (settings.plates.show_names && (scene.plates.size() > 1 || !name.isEmpty())) {
      const QString number = tr("Plate %1").arg(i + 1);
      words.append(name.isEmpty() ? number : tr("%1: %2").arg(number, name));
    }
    // All have the same.
    if (settings.plates.show_size && i == 0) {
      const auto length = [](double millimeters) {
        return QLocale().toString(millimeters / UserSettings::Instance().unitMillimeters(), 'g', 5);
      };
      words.append(tr("%1 × %2 × %3 %4")
                       .arg(length(scene.bed.width_mm), length(scene.bed.depth_mm),
                            length(scene.bed.height_mm), UserSettings::Instance().unitName()));
    }
    labels.append(words.join(QStringLiteral(" · ")));
  }
  if (labels != plate_labels_) {
    plate_labels_ = std::move(labels);
    emit plateLabelsChanged();
  }
  emit plateSpotsChanged();
}

Matrix4 Viewport::GridFrame() const {
  return document_->work_plane().value_or(Matrix4::Translation(document_->origin()));
}

bool Viewport::ShowsEndlessGrid() const {
  return document_ && (DocumentModel::IsDesign() || document_->hasWorkPlane());
}

double Viewport::GridStepNow() const {
  const Settings& settings = UserSettings::Instance().settings();
  if (!ShowsEndlessGrid()) {
    return settings.plates.grid_step.mm;
  }
  const double fixed = settings.ground.step.mm;
  return fixed > 0 ? fixed
                   : VisibleStep(camera_, Size(), UserSettings::Instance().unitMillimeters());
}

void Viewport::UpdateAxisLabels() {
  const Settings& settings = UserSettings::Instance().settings();
  std::vector<AxisLabelModel::Row> rows;
  if (ShowsEndlessGrid() && settings.ground.show_labels && width() > 0 && height() > 0) {
    const double unit = UserSettings::Instance().unitMillimeters();
    const auto text_of = [unit](const AxisLabel& label) {
      constexpr std::array kLetters = {'X', 'Y', 'Z'};
      if (label.is_letter) {
        return tr("%1 (%2)").arg(
            QChar::fromLatin1(kLetters.at(static_cast<std::size_t>(label.axis))),
            UserSettings::Instance().unitName());
      }
      constexpr int kDigits = 9;
      return QLocale().toString(label.distance_mm / unit, 'g', kDigits);
    };
    const QFontMetricsF font{QGuiApplication::font()};
    const auto size_of = [&](const AxisLabel& label) {
      return ViewSize{font.horizontalAdvance(text_of(label)), font.height()};
    };
    std::vector<ViewArea> covered;
    for (const QRectF& area : covered_areas_) {
      covered.push_back({area.left(), area.top(), area.right(), area.bottom()});
    }
    const double fixed = settings.ground.step.mm;
    for (const AxisLabel& label :
         LabelsOfAxes(camera_, Size(), GridFrame(), fixed > 0 ? fixed : unit, GridStepNow(),
                      size_of, covered)) {
      const bool is_origin = !label.is_letter && label.distance_mm == 0;
      rows.push_back(
          {text_of(label), label.x, label.y, is_origin ? -1 : static_cast<int>(label.axis)});
    }
  }
  axis_labels_.Show(std::move(rows));
}

void Viewport::UpdateDimensionLabels() {
  std::vector<AxisLabelModel::Row> rows;
  const ScenePtr scene = ShownScene();
  if (!UserSettings::Instance().showDimensions() || IsEditingMesh()) {
    dimension_labels_.Show({});
    return;
  }
  for (std::size_t i = 0; i < scene->dimensions.size(); ++i) {
    const Dimension& dimension = scene->dimensions[i];
    const auto shown = ShownLine(*scene, dimension);
    if (!shown) {
      continue;
    }
    const Vec3d middle = (shown->line.on_first + shown->line.on_second) * 0.5;
    const auto seen = camera_.Seen(camera_.ViewMatrix().TransformPoint(middle), AspectRatio());
    if (seen && seen->x >= 0 && seen->x <= 1 && seen->y >= 0 && seen->y <= 1) {
      const QString length = UserSettings::Instance().LengthText(shown->Length());
      rows.push_back(
          {dimension.kind == Dimension::Kind::kDiameter ? tr("⌀ %1").arg(length) : length,
           seen->x * width(), seen->y * height(), static_cast<int>(i)});
    }
  }
  dimension_labels_.Show(std::move(rows));
}

std::optional<DimensionLine> Viewport::ShownLine(const Scene& scene,
                                                 const Dimension& dimension) const {
  const Selection hidden = document_ ? document_->Hidden(scene) : Selection();
  const bool is_hidden = std::ranges::any_of(
      dimension.ends, [&](const DimensionEnd& end) { return hidden.contains(end.copy); });
  return is_hidden ? std::nullopt : LineOf(scene, dimension);
}

void Viewport::AddDimensions(ViewportFrame& frame) const {
  const ScenePtr scene = ShownScene();
  Outline outline{{}, dimension_color_};
  for (const Dimension& dimension : scene->dimensions) {
    if (const auto shown = ShownLine(*scene, dimension)) {
      outline.lines.push_back({shown->line.on_first, shown->line.on_second});
      outline.markers.push_back(shown->line.on_first);
      outline.markers.push_back(shown->line.on_second);
      if (shown->extension) {
        outline.lines.push_back(*shown->extension);
      }
    }
  }
  if (!outline.lines.empty()) {
    frame.outlines.push_back(std::move(outline));
  }
}

QList<QPointF> Viewport::plateSpots() const {
  QList<QPointF> result;
  if (!document_ || DocumentModel::IsDesign()) {
    return result;
  }
  const Scene& scene = *document_->scene();
  const Matrix4 view = camera_.ViewMatrix();
  const auto seen = [&](const Vec3d& point) -> std::optional<QPointF> {
    const auto spot = camera_.Seen(view.TransformPoint(point), AspectRatio());
    return spot ? std::optional(QPointF(spot->x * width(), spot->y * height())) : std::nullopt;
  };
  for (std::size_t i = 0; i < scene.plates.size(); ++i) {
    const Vec3d left = scene.PlateOrigin(i);
    const auto from = seen(left);
    const auto to = seen(left + Vec3d{scene.bed.width_mm, 0, 0});
    // Far away, the texts of plates would lie on each other.
    constexpr double kLeastLength = 60;
    const bool has_room =
        from && to && std::hypot(to->x() - from->x(), to->y() - from->y()) >= kLeastLength;
    result.append(has_room ? *from : QPointF(-1, -1));
  }
  return result;
}

void Viewport::UpdatePaintLayers() {
  std::set<PaintLayer> now =
      document_ ? LayersOf(*document_->scene()) : std::set{PaintLayer::kColors};
  if (now == paint_layers_) {
    return;
  }
  paint_layers_ = std::move(now);
  if (!paint_layers_.contains(paint_layer_)) {
    paint_layer_ = PaintLayer::kColors;
    update();
  }
  emit paintLayerChanged();
}

void Viewport::setPaintLayer(int layer) {
  const auto chosen = static_cast<PaintLayer>(layer);
  if (chosen != paint_layer_ && paint_layers_.contains(chosen)) {
    paint_layer_ = chosen;
    update();
    emit paintLayerChanged();
  }
}

QList<int> Viewport::paintLayers() const {
  QList<int> result;
  for (const PaintLayer layer : paint_layers_) {
    result.append(static_cast<int>(layer));
  }
  return result;
}

void Viewport::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, [this] {
      anchor_position_.reset();
      CancelHandleDrag();
      UpdatePlateLabels();
      UpdatePaintLayers();
      update();
    });
    connect(document_, &DocumentModel::platesChecked, this, &QQuickItem::update);
    connect(document_, &DocumentModel::originChanged, this, [this] {
      anchor_position_.reset();
      if (picking_ == Picking::kOrigin) {
        SetPicking(Picking::kNone);
      }
      CancelHandleDrag();
      UpdatePlateLabels();
      update();
    });
    connect(document_, &DocumentModel::selectionChanged, this, [this] {
      CancelHandleDrag();
      update();
    });
    connect(document_, &DocumentModel::selectionBoundsChanged, this, &Viewport::UpdateHandleFrame);
    connect(document_, &DocumentModel::arrangeOptionsChanged, this, [this] {
      if (picking_ == Picking::kPivot) {
        SetPicking(Picking::kNone);
      }
      CancelHandleDrag();
      UpdateHandleFrame();
    });
    connect(document_, &DocumentModel::meshesChecked, this, &QQuickItem::update);
    connect(document_, &DocumentModel::isolationChanged, this, [this] {
      anchor_position_.reset();
      UpdateDimensionLabels();
      update();
    });
    connect(document_, &DocumentModel::opened, this, [this] {
      SetPicking(Picking::kNone);
      zoomToFit();
      LogWhenShown();
    });
  }
  if (document_ && document_->scene()->objects.empty()) {
    // The view may have no size yet.
    camera_.FitTo(document_->scene()->PlateBounds(), kUsualAspectRatio);
  }
  UpdatePlateLabels();
  update();
  UpdateHandleFrame();
  emit documentChanged();
}

void Viewport::setSolidTool(SolidTool* tool) {
  if (tool == solid_tool_) {
    return;
  }
  if (solid_tool_) {
    disconnect(solid_tool_, nullptr, this, nullptr);
  }
  solid_tool_ = tool;
  if (solid_tool_) {
    connect(solid_tool_, &SolidTool::modeChanged, this, [this] {
      CancelHandleDrag();
      SetPicking(Picking::kNone);
      hovered_.reset();
      update();
    });
    connect(solid_tool_, &SolidTool::requestChanged, this, &QQuickItem::update);
    connect(solid_tool_, &SolidTool::previewChanged, this, &QQuickItem::update);
    connect(solid_tool_, &SolidTool::pullApartChanged, this, &QQuickItem::update);
  }
  update();
  emit solidToolChanged();
}

void Viewport::setMeasureTool(MeasureTool* tool) {
  if (tool == measure_tool_) {
    return;
  }
  if (measure_tool_) {
    disconnect(measure_tool_, nullptr, this, nullptr);
  }
  measure_tool_ = tool;
  if (measure_tool_) {
    connect(measure_tool_, &MeasureTool::changed, this, [this] {
      UpdateCursor();
      update();
      emit measureSpotChanged();
    });
  }
  UpdateCursor();
  update();
  emit measureToolChanged();
  emit measureSpotChanged();
}

void Viewport::setPlaceTool(PlaceTool* tool) {
  if (tool == place_tool_) {
    return;
  }
  if (place_tool_) {
    disconnect(place_tool_, nullptr, this, nullptr);
  }
  place_tool_ = tool;
  if (place_tool_) {
    connect(place_tool_, &PlaceTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit placeToolChanged();
}

void Viewport::setScrewTool(ScrewTool* tool) {
  if (tool == screw_tool_) {
    return;
  }
  if (screw_tool_) {
    disconnect(screw_tool_, nullptr, this, nullptr);
  }
  screw_tool_ = tool;
  if (screw_tool_) {
    connect(screw_tool_, &ScrewTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit screwToolChanged();
}

void Viewport::setFaceTool(FaceTool* tool) {
  if (tool == face_tool_) {
    return;
  }
  if (face_tool_) {
    disconnect(face_tool_, nullptr, this, nullptr);
  }
  face_tool_ = tool;
  if (face_tool_) {
    connect(face_tool_, &FaceTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit faceToolChanged();
}

void Viewport::setColorTool(ColorTool* tool) {
  if (tool == color_tool_) {
    return;
  }
  if (color_tool_) {
    disconnect(color_tool_, nullptr, this, nullptr);
  }
  color_tool_ = tool;
  if (color_tool_) {
    connect(color_tool_, &ColorTool::changed, this, [this] {
      MoveBrush(brush_position_);
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit colorToolChanged();
}

void Viewport::setFaceSelectTool(FaceSelectTool* tool) {
  if (tool == face_select_tool_) {
    return;
  }
  if (face_select_tool_) {
    disconnect(face_select_tool_, nullptr, this, nullptr);
  }
  face_select_tool_ = tool;
  if (face_select_tool_) {
    connect(face_select_tool_, &FaceSelectTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit faceSelectToolChanged();
}

void Viewport::setMeshEditTool(MeshEditTool* tool) {
  if (tool == mesh_edit_tool_) {
    return;
  }
  if (mesh_edit_tool_) {
    disconnect(mesh_edit_tool_, nullptr, this, nullptr);
  }
  mesh_edit_tool_ = tool;
  if (mesh_edit_tool_) {
    connect(mesh_edit_tool_, &MeshEditTool::changed, this, [this] {
      UpdateCursor();
      MoveBrush(brush_position_);
      UpdateDimensionLabels();
      update();
    });
  }
  UpdateCursor();
  update();
  emit meshEditToolChanged();
}

void Viewport::setMeshChangeTool(MeshChangeTool* tool) {
  if (tool == mesh_change_tool_) {
    return;
  }
  if (mesh_change_tool_) {
    disconnect(mesh_change_tool_, nullptr, this, nullptr);
  }
  mesh_change_tool_ = tool;
  if (mesh_change_tool_) {
    connect(mesh_change_tool_, &MeshChangeTool::changed, this, [this] {
      if (IsEditingMesh() && !mesh_change_tool_->HasHandles()) {
        hovered_.reset();
      }
      update();
    });
  }
  CameraChanged();
  emit meshChangeToolChanged();
}

void Viewport::setMeshFaults(MeshFaultModel* faults) {
  if (faults == mesh_faults_) {
    return;
  }
  if (mesh_faults_) {
    disconnect(mesh_faults_, nullptr, this, nullptr);
  }
  mesh_faults_ = faults;
  if (mesh_faults_) {
    connect(mesh_faults_, &MeshFaultModel::chosen, this, &Viewport::ShowMeshFault);
  }
  emit meshFaultsChanged();
}

void Viewport::setCopyTool(CopyTool* tool) {
  if (tool == copy_tool_) {
    return;
  }
  if (copy_tool_) {
    disconnect(copy_tool_, nullptr, this, nullptr);
  }
  copy_tool_ = tool;
  if (copy_tool_) {
    connect(copy_tool_, &CopyTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit copyToolChanged();
}

void Viewport::setWorkPlaneTool(WorkPlaneTool* tool) {
  if (tool == work_plane_tool_) {
    return;
  }
  if (work_plane_tool_) {
    disconnect(work_plane_tool_, nullptr, this, nullptr);
  }
  work_plane_tool_ = tool;
  if (work_plane_tool_) {
    connect(work_plane_tool_, &WorkPlaneTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit workPlaneToolChanged();
}

void Viewport::setTextTool(TextTool* tool) {
  if (tool == text_tool_) {
    return;
  }
  if (text_tool_) {
    disconnect(text_tool_, nullptr, this, nullptr);
  }
  text_tool_ = tool;
  if (text_tool_) {
    connect(text_tool_, &TextTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit textToolChanged();
}

void Viewport::setOutlineTool(OutlineTool* tool) {
  if (tool == outline_tool_) {
    return;
  }
  if (outline_tool_) {
    disconnect(outline_tool_, nullptr, this, nullptr);
  }
  outline_tool_ = tool;
  if (outline_tool_) {
    connect(outline_tool_, &OutlineTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
    connect(outline_tool_, &OutlineTool::lookRequested, this, &Viewport::LookAtOutline);
  }
  UpdateCursor();
  update();
  emit outlineToolChanged();
}

void Viewport::setHollowTool(HollowTool* tool) {
  if (tool == hollow_tool_) {
    return;
  }
  if (hollow_tool_) {
    disconnect(hollow_tool_, nullptr, this, nullptr);
  }
  hollow_tool_ = tool;
  if (hollow_tool_) {
    connect(hollow_tool_, &HollowTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit hollowToolChanged();
}

void Viewport::setPluginTool(PluginTool* tool) {
  if (tool == plugin_tool_) {
    return;
  }
  if (plugin_tool_) {
    disconnect(plugin_tool_, nullptr, this, nullptr);
  }
  plugin_tool_ = tool;
  if (plugin_tool_) {
    connect(plugin_tool_, &PluginTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit pluginToolChanged();
}

void Viewport::setSimplifyTool(SimplifyTool* tool) {
  if (tool == simplify_tool_) {
    return;
  }
  if (simplify_tool_) {
    disconnect(simplify_tool_, nullptr, this, nullptr);
  }
  simplify_tool_ = tool;
  if (simplify_tool_) {
    connect(simplify_tool_, &SimplifyTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit simplifyToolChanged();
}

void Viewport::setSmoothTool(SmoothTool* tool) {
  if (tool == smooth_tool_) {
    return;
  }
  if (smooth_tool_) {
    disconnect(smooth_tool_, nullptr, this, nullptr);
  }
  smooth_tool_ = tool;
  if (smooth_tool_) {
    connect(smooth_tool_, &SmoothTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit smoothToolChanged();
}

void Viewport::setThreadTool(ThreadTool* tool) {
  if (tool == thread_tool_) {
    return;
  }
  if (thread_tool_) {
    disconnect(thread_tool_, nullptr, this, nullptr);
  }
  thread_tool_ = tool;
  if (thread_tool_) {
    connect(thread_tool_, &ThreadTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit threadToolChanged();
}

void Viewport::setEdgeTool(EdgeTool* tool) {
  if (tool == edge_tool_) {
    return;
  }
  if (edge_tool_) {
    disconnect(edge_tool_, nullptr, this, nullptr);
  }
  edge_tool_ = tool;
  if (edge_tool_) {
    connect(edge_tool_, &EdgeTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit edgeToolChanged();
}

void Viewport::setOffsetTool(OffsetTool* tool) {
  if (tool == offset_tool_) {
    return;
  }
  if (offset_tool_) {
    disconnect(offset_tool_, nullptr, this, nullptr);
  }
  offset_tool_ = tool;
  if (offset_tool_) {
    connect(offset_tool_, &OffsetTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit offsetToolChanged();
}

void Viewport::setThickenTool(ThickenTool* tool) {
  if (tool == thicken_tool_) {
    return;
  }
  if (thicken_tool_) {
    disconnect(thicken_tool_, nullptr, this, nullptr);
  }
  thicken_tool_ = tool;
  if (thicken_tool_) {
    connect(thicken_tool_, &ThickenTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit thickenToolChanged();
}

void Viewport::setExtrudeTool(ExtrudeTool* tool) {
  if (tool == extrude_tool_) {
    return;
  }
  if (extrude_tool_) {
    disconnect(extrude_tool_, nullptr, this, nullptr);
  }
  extrude_tool_ = tool;
  if (extrude_tool_) {
    connect(extrude_tool_, &ExtrudeTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit extrudeToolChanged();
}

void Viewport::setFitTool(FitTool* tool) {
  if (tool == fit_tool_) {
    return;
  }
  if (fit_tool_) {
    disconnect(fit_tool_, nullptr, this, nullptr);
  }
  fit_tool_ = tool;
  if (fit_tool_) {
    connect(fit_tool_, &FitTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit fitToolChanged();
}

void Viewport::setBalanceTool(BalanceTool* tool) {
  if (tool == balance_tool_) {
    return;
  }
  if (balance_tool_) {
    disconnect(balance_tool_, nullptr, this, nullptr);
  }
  balance_tool_ = tool;
  if (balance_tool_) {
    connect(balance_tool_, &BalanceTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
  }
  UpdateCursor();
  update();
  emit balanceToolChanged();
}

void Viewport::setOverhangTool(OverhangTool* tool) {
  if (tool == overhang_tool_) {
    return;
  }
  if (overhang_tool_) {
    disconnect(overhang_tool_, nullptr, this, nullptr);
  }
  overhang_tool_ = tool;
  if (overhang_tool_) {
    connect(overhang_tool_, &OverhangTool::changed, this, [this] { update(); });
  }
  update();
  emit overhangToolChanged();
}

void Viewport::setThinWallTool(ThinWallTool* tool) {
  if (tool == thin_wall_tool_) {
    return;
  }
  if (thin_wall_tool_) {
    disconnect(thin_wall_tool_, nullptr, this, nullptr);
  }
  thin_wall_tool_ = tool;
  if (thin_wall_tool_) {
    connect(thin_wall_tool_, &ThinWallTool::changed, this, [this] { update(); });
  }
  update();
  emit thinWallToolChanged();
}

void Viewport::setRepairTool(RepairTool* tool) {
  if (tool == repair_tool_) {
    return;
  }
  if (repair_tool_) {
    disconnect(repair_tool_, nullptr, this, nullptr);
  }
  repair_tool_ = tool;
  if (repair_tool_) {
    connect(repair_tool_, &RepairTool::changed, this, [this] {
      UpdateCursor();
      update();
    });
    connect(repair_tool_, &RepairTool::pictureChanged, this, &QQuickItem::update);
  }
  update();
  emit repairToolChanged();
}

void Viewport::AddPlateFaults(ViewportFrame& frame) const {
  const Selection hidden = document_->Hidden(*frame.scene);
  for (const Object& object : frame.scene->objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const InstanceId id{object.id, i};
      // What is selected has a box already.
      if (document_->plate_faults().contains(id) && !document_->selection().contains(id) &&
          !hidden.contains(id)) {
        frame.boxes.push_back({frame.scene->WorldBounds(object, object.instances[i]), hole_color_});
      }
    }
  }
}

void Viewport::AddRepair(ViewportFrame& frame) const {
  if (const ScenePtr preview = repair_tool_->preview()) {
    frame.scene = preview;
  }
  if (!repair_tool_->lines().empty()) {
    frame.outlines.push_back({repair_tool_->lines(), repair_color_});
  }
  if (const auto place = repair_tool_->change_place()) {
    // The line may be too short to be seen.
    frame.outlines.push_back(
        {.lines = {*place}, .color = hole_color_, .markers = {place->front()}});
  }
}

QPointF Viewport::measureSpot() const {
  const auto line = IsMeasuring() ? measure_tool_->line() : std::nullopt;
  if (line) {
    const Vec3d middle = (line->on_first + line->on_second) * 0.5;
    if (const auto seen =
            camera_.Seen(camera_.ViewMatrix().TransformPoint(middle), AspectRatio())) {
      return {seen->x * width(), seen->y * height()};
    }
  }
  return {-1, -1};
}

void Viewport::AddMeasuring(ViewportFrame& frame) const {
  // What is under the pointer, then what was clicked on top of it, then the line.
  const auto add = [&](const MeasuredThing& thing, const QColor& color) {
    if (thing.object) {
      if (const auto bounds = frame.scene->WorldBounds(Selection{*thing.object})) {
        frame.boxes.push_back({*bounds, color});
      }
      return;
    }
    AddFeature(frame, thing.feature, color);
  };
  if (const auto& hovered = measure_tool_->hovered()) {
    add(*hovered, active_handle_color_);
  }
  const std::vector<MeasuredThing>& clicked = measure_tool_->clicked();
  const std::optional<std::size_t> moving = measure_tool_->moving();
  for (std::size_t i = 0; i < clicked.size(); ++i) {
    add(clicked[i], i == moving ? active_handle_color_ : cutter_color_);
  }
  if (const auto line = measure_tool_->line()) {
    frame.outlines.push_back(
        {{{line->on_first, line->on_second}}, cutter_color_, {line->on_first, line->on_second}});
  }
}

void Viewport::AddFeature(ViewportFrame& frame, const Feature& feature, const QColor& color) const {
  Outline outline{feature.outline, color};
  if (feature.outline.empty()) {
    outline.markers.push_back(feature.point);
  } else if (feature.uses_middle()) {
    const Vec3d half = feature.direction * (feature.length / 2);
    outline.lines.push_back({feature.point - half, feature.point + half});
    outline.markers.push_back(feature.point);
  }
  frame.outlines.push_back(std::move(outline));
}

void Viewport::AddPlacing(ViewportFrame& frame) const {
  if (const auto& hovered = place_tool_->hovered()) {
    AddFeature(frame, *hovered, active_handle_color_);
  }
  if (const ScenePtr& preview = place_tool_->preview()) {
    frame.scene = preview;
  } else if (const auto& moving = place_tool_->moving()) {
    AddFeature(frame, *moving, selection_color_);
  }
  if (const auto& target = place_tool_->target()) {
    AddFeature(frame, *target, cutter_color_);
  }
}

void Viewport::HoverForTool() {
  if (IsOutlining() && outline_tool_->isChoosingFace() && document_ && hover_position_ && !press_) {
    outline_tool_->HoverFace(PickFrom(RayAt(*hover_position_)));
  }
  if (IsMeasuring() && document_ && hover_position_ && !press_) {
    const auto hit = PickFrom(RayAt(*hover_position_));
    measure_tool_->Hover(hit, hit ? ReachAt(hit->point) : 0);
  }
  if (IsPlacing() && document_ && hover_position_ && !press_) {
    place_tool_->Hover(PickFrom(RayAt(*hover_position_)));
  }
  if (IsMakingScrewHoles() && document_ && hover_position_ && !press_) {
    const auto hit = PickFrom(RayAt(*hover_position_));
    screw_tool_->Hover(hit, hit ? ReachAt(hit->point) : 0);
  }
  if (IsMakingThreads() && document_ && hover_position_ && !press_) {
    const auto hit = PickFrom(RayAt(*hover_position_));
    thread_tool_->Hover(hit, hit ? ReachAt(hit->point) : 0);
  }
  if (IsRoundingEdges() && document_ && hover_position_ && !press_) {
    const auto hit = PickFrom(RayAt(*hover_position_));
    edge_tool_->Hover(hit, hit ? ReachAt(hit->point) : 0);
  }
  if (IsSelectingFaces() && document_ && hover_position_ && !press_) {
    face_select_tool_->Hover(PickFrom(RayAt(*hover_position_)));
  }
  if (IsEditingMesh() && document_ && hover_position_ && !press_) {
    HoverMesh(*hover_position_);
  }
  if (IsColoring() && document_ && hover_position_ && !press_) {
    color_tool_->Hover(PickFrom(RayAt(*hover_position_)));
  }
  if (IsCopying() && document_ && hover_position_ && !press_) {
    copy_tool_->Hover(PickFrom(RayAt(*hover_position_)));
  }
  if (IsChoosingPlane() && document_ && hover_position_ && !press_) {
    work_plane_tool_->Hover(PickFrom(RayAt(*hover_position_)));
  }
  if (IsPlacingText() && document_ && hover_position_ && !press_) {
    text_tool_->Hover(PickFrom(RayAt(*hover_position_)));
  }
  if (IsHollowing() && document_ && hover_position_ && !press_) {
    hollow_tool_->Hover(PickFrom(RayAt(*hover_position_)));
  }
  if (IsMovingFace() && document_ && hover_position_ && !press_) {
    // The arrow is in front of all faces.
    face_tool_->Hover(HandleUnder(*hover_position_) ? std::nullopt
                                                    : PickFrom(RayAt(*hover_position_)));
  }
}

void Viewport::HoverMesh(const QPointF& position) {
  const bool is_handle = HandleUnder(position).has_value();
  const bool is_pending = mesh_change_tool_ && mesh_change_tool_->isPending();
  const auto hit = is_handle || is_pending ? std::nullopt : PickFrom(RayAt(position));
  const bool is_for_way = mesh_change_tool_ && mesh_change_tool_->isChoosingEdge();
  mesh_edit_tool_->Hover(is_for_way || IsBrushing() ? std::nullopt : hit);
  if (is_for_way) {
    mesh_change_tool_->HoverEdge(hit);
  }
}

bool Viewport::IsBrushing() const {
  return IsEditingMesh() && mesh_edit_tool_->CanBrush() &&
         !(mesh_change_tool_ &&
           (mesh_change_tool_->isPending() || mesh_change_tool_->isChoosingEdge()));
}

bool Viewport::IsPainting() const { return document_ && IsColoring() && color_tool_->CanBrush(); }

double Viewport::BrushWidth(const QPointF& position) {
  if (IsBrushing()) {
    return mesh_edit_tool_->brushSize();
  }
  if (const auto hit = PickFrom(RayAt(position))) {
    paint_width_ = color_tool_->brushSize() / MillimetersPerPoint(camera_, hit->point, Size());
  } else if (!press_) {
    return 0;
  }
  return paint_width_;
}

void Viewport::ChangeBrushSize(double factor) {
  if (IsPainting()) {
    color_tool_->setBrushSize(color_tool_->brushSize() * factor);
  } else if (mesh_edit_tool_) {
    mesh_edit_tool_->setBrushSize(mesh_edit_tool_->brushSize() * factor);
  }
}

void Viewport::PaintAlong(const QPointF& from, const QPointF& to) {
  // A quick movement has places far from each other, and the surface may bend between them.
  constexpr int kMostSteps = 8;
  const QPointF way = to - from;
  const double length = std::hypot(way.x(), way.y());
  const double step = std::max(paint_width_ / 2, 2.0);
  const int steps = std::clamp(static_cast<int>(std::ceil(length / step)), 1, kMostSteps);
  for (int i = 1; i <= steps; ++i) {
    color_tool_->StrokeTo(PickFrom(RayAt(from + (way * i / steps))));
  }
}

void Viewport::MoveBrush(const std::optional<QPointF>& position) {
  brush_position_ = position;
  QRectF circle;
  const bool is_used = press_ && (press_->is_sweep || press_->is_stroke);
  if (position && (IsBrushing() || IsPainting()) && !handle_drag_ &&
      (is_used || (!press_ && !HandleUnder(*position)))) {
    const double size = BrushWidth(*position);
    circle = QRectF(position->x() - (size / 2), position->y() - (size / 2), size, size);
  }
  if (circle != brush_circle_) {
    brush_circle_ = circle;
    emit brushCircleChanged();
  }
}

void Viewport::ClickMesh(const std::optional<PickHit>& hit, bool toggles) {
  if (mesh_change_tool_ && mesh_change_tool_->isChoosingEdge()) {
    mesh_change_tool_->ClickEdge(hit);
  } else if (mesh_change_tool_ && mesh_change_tool_->isPending()) {
    mesh_change_tool_->RefuseClick();
  } else {
    mesh_edit_tool_->Click(hit, toggles);
  }
}

double Viewport::ReachAt(const Vec3d& point) const {
  // A handle has the same size everywhere on the screen.
  constexpr double kPartOfHandle = 0.09;
  return HandleLength(camera_, point, Size()) * kPartOfHandle;
}

void Viewport::UpdateCursor() {
  if (picking_ != Picking::kNone || IsPointing()) {
    setCursor(Qt::CrossCursor);
  } else {
    unsetCursor();
  }
}

void Viewport::setSection(SectionView* section) {
  if (section == section_) {
    return;
  }
  if (section_) {
    disconnect(section_, nullptr, this, nullptr);
  }
  section_ = section;
  if (section_) {
    connect(section_, &SectionView::changed, this, [this] {
      if (!section_->isActive()) {
        CancelHandleDrag();
        hovered_.reset();
      }
      anchor_position_.reset();
      update();
    });
  }
  update();
  emit sectionChanged();
}

Viewport::PlaneUse Viewport::plane_use() const {
  if (IsCombining()) {
    return solid_tool_->mode() == static_cast<int>(SolidTool::Mode::kSplit) ? PlaneUse::kSplit
                                                                            : PlaneUse::kNone;
  }
  // What is selected has its own handles.
  const bool is_free = (!document_ || document_->selection().empty()) && !IsPointing();
  return section_ && section_->isActive() && is_free && picking_ == Picking::kNone
             ? PlaneUse::kSection
             : PlaneUse::kNone;
}

Matrix4 Viewport::PlaneFrame() const {
  return plane_use() == PlaneUse::kSection ? section_->plane_frame() : solid_tool_->plane_frame();
}

void Viewport::SetPlaneFrame(const Matrix4& frame) {
  if (plane_use() == PlaneUse::kSection) {
    section_->SetPlaneFrame(frame);
  } else {
    solid_tool_->SetPlaneFrame(frame);
  }
}

std::optional<PickHit> Viewport::PickFrom(const Ray& ray) const {
  if (IsEditingMesh() && mesh_edit_tool_->isEditing()) {
    // Everything else is seen through.
    return Pick(*mesh_edit_tool_->clickable_scene(), ray, {},
                section_ ? section_->cut() : std::optional<Cut>());
  }
  const Scene& scene = *document_->scene();
  return Pick(scene, ray, document_->Hidden(scene),
              section_ ? section_->cut() : std::optional<Cut>());
}

std::optional<QColor> Viewport::InsideColor() const {
  const QList<SurfaceChoice> choices = solid_tool_->surfaceChoices();
  const int chosen = solid_tool_->surfaceChoice();
  if (!solid_tool_->keepsPainting() || chosen >= choices.size() ||
      choices[chosen].color.alpha() == 0) {
    return std::nullopt;
  }
  return choices[chosen].color;
}

void Viewport::AddCombining(ViewportFrame& frame) const {
  if (const auto& split = solid_tool_->split_view()) {
    // Not the result, so that it follows the plane at once, also for large models.
    const double gap = solid_tool_->SplitGap();
    const KeptSide kept = solid_tool_->kept_side();
    frame.split = {.plane = solid_tool_->split_plane(),
                   .objects = split->cut,
                   .lines = {split, &split->lines},
                   .line_color = cutter_color_,
                   .gap_mm = gap,
                   .keeps_above = kept != KeptSide::kBelow,
                   .keeps_below = kept != KeptSide::kAbove,
                   .shows_painting = solid_tool_->keepsPainting(),
                   .inside_color = InsideColor()};
    if (gap > 0) {
      frame.selection.clear();
      frame.boxes.clear();
      frame.outlines.push_back({ClosedLine(solid_tool_->PlaneOutline()), cutter_color_});
      return;  // Boxes would no longer be around them.
    }
  } else if (const ScenePtr result = solid_tool_->preview()) {
    frame.scene = result;
  }
  // The boxes show what goes in, since it may no longer be in the scene.
  frame.selection.clear();
  frame.boxes.clear();
  for (const Bounds& bounds : solid_tool_->BaseBounds()) {
    frame.boxes.push_back({bounds, selection_color_});
  }
  for (const Bounds& bounds : solid_tool_->OtherBounds()) {
    frame.boxes.push_back({bounds, cutter_color_});
  }
  if (HasPlane()) {
    frame.outlines.push_back({ClosedLine(solid_tool_->PlaneOutline()), cutter_color_});
  }
  AddJoinEdges(frame);
}

void Viewport::AddJoinEdges(ViewportFrame& frame) const {
  const std::vector<JoinEdge>& edges = solid_tool_->join_edges().list;
  const auto middle = [](const JoinEdge& edge) {
    Vec3d sum;
    for (const Vec3d& corner : edge.outline) {
      sum = sum + corner;
    }
    return sum * (1 / static_cast<double>(edge.outline.size()));
  };
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const JoinEdge& edge = edges[i];
    const bool is_active = i == hovered_opening_ || i == solid_tool_->picked_opening();
    const QColor usual = edge.partner ? repair_color_ : hole_color_;
    Outline outline{ClosedLine(edge.outline), is_active ? active_handle_color_ : usual};
    if (edge.partner && *edge.partner > i && *edge.partner < edges.size()) {
      // From one to the other, so that it is clear which belong together.
      outline.lines.push_back({middle(edge), middle(edges[*edge.partner])});
    }
    frame.outlines.push_back(std::move(outline));
  }
}

std::optional<std::size_t> Viewport::OpeningUnder(const QPointF& position) const {
  if (!IsPairing()) {
    return std::nullopt;
  }
  constexpr double kReachPixels = 12;
  const Matrix4 view = camera_.ViewMatrix();
  std::optional<std::size_t> found;
  double nearest = kReachPixels;
  const std::vector<JoinEdge>& edges = solid_tool_->join_edges().list;
  for (std::size_t i = 0; i < edges.size(); ++i) {
    QPointF previous;
    bool has_previous = false;
    const std::vector<Vec3d>& outline = edges[i].outline;
    for (std::size_t j = 0; j <= outline.size(); ++j) {
      const auto seen =
          camera_.Seen(view.TransformPoint(outline[j % outline.size()]), AspectRatio());
      if (!seen) {
        has_previous = false;
        continue;
      }
      const QPointF now(seen->x * width(), seen->y * height());
      const QPointF from = has_previous ? previous : now;
      const QPointF along = now - from;
      const double square = QPointF::dotProduct(along, along);
      const double part =
          square > 0 ? std::clamp(QPointF::dotProduct(position - from, along) / square, 0.0, 1.0)
                     : 0;
      const double distance = QLineF(from + along * part, position).length();
      if (distance < nearest) {
        nearest = distance;
        found = i;
      }
      previous = now;
      has_previous = true;
    }
  }
  return found;
}

void Viewport::HoverOpening(const std::optional<QPointF>& position) {
  const std::optional<std::size_t> now = position ? OpeningUnder(*position) : std::nullopt;
  if (now != hovered_opening_) {
    hovered_opening_ = now;
    update();
  }
}

void Viewport::LogWhenShown() {
  disconnect(shown_connection_);
  if (window() == nullptr) {
    return;
  }
  // The first picture to be finished may have been started before the file was open.
  shown_connection_ = connect(
      window(), &QQuickWindow::frameSwapped, this,
      [this, is_second = false]() mutable {
        if (!is_second) {
          is_second = true;
          update();
          return;
        }
        disconnect(shown_connection_);
        if (document_) {
          document_->LogShown();
        }
      },
      Qt::QueuedConnection);
}

void Viewport::setAzimuth(double degrees) {
  if (degrees == camera_.azimuth_degrees) {
    return;
  }
  camera_.azimuth_degrees = degrees;
  anchor_position_.reset();
  CameraChanged();
}

void Viewport::zoomToFit() {
  const ScenePtr scene = document_ ? document_->scene() : std::make_shared<const Scene>();
  Selection visible = AllCopies(*scene);
  if (document_) {
    for (const InstanceId& id : document_->Hidden(*scene)) {
      visible.erase(id);
    }
  }
  FitTo(scene->WorldBounds(visible).value_or(scene->PlateBounds()));
}

void Viewport::zoomToFault(const FaultListModel* faults, int row) {
  const std::optional<Bounds> place = faults != nullptr ? faults->PlaceOf(row) : std::nullopt;
  if (place) {
    FitAround(*place);
  }
}

void Viewport::EndOtherTools() {
  CancelHandleDrag();
  SetPicking(Picking::kNone);
  if (IsCombining()) {
    solid_tool_->cancel();
  }
  StopPointing();
  hovered_.reset();
}

void Viewport::repairWith(const RepairScripts* scripts, int memory_mib) {
  if (repair_tool_) {
    EndOtherTools();
    repair_tool_->startScript(scripts, memory_mib);
  }
}

void Viewport::zoomToRepairChange() {
  const auto place = repair_tool_ ? repair_tool_->change_place() : std::nullopt;
  if (place) {
    FitAround(Bounds{place->front(), place->front()}.MergedWith({place->back(), place->back()}));
  }
}

void Viewport::editOutline() {
  if (outline_tool_) {
    EndOtherTools();
    outline_tool_->edit();
  }
}

void Viewport::LookAtOutline() {
  const Matrix4& frame = outline_tool_->frame();
  const Vec3d facing = frame.TransformVector({0, 0, 1});
  const Vec3d right = frame.TransformVector({1, 0, 0});
  camera_.LookStraightAt(facing, right);
  if (outline_tool_->isMaking()) {
    // From the side, so that it has a depth. Not from below the plates.
    constexpr double kAside = 30;
    camera_.azimuth_degrees = std::remainder(camera_.azimuth_degrees + kAside, 360.0);
    camera_.elevation_degrees += camera_.elevation_degrees > kAside ? -2 * kAside + 5 : kAside;
  }
  FitTo(outline_tool_->BoundsToShow());
}

std::optional<OutlineTool::Pointer> Viewport::PointerOnOutline(const QPointF& position,
                                                               Qt::KeyboardModifiers held) const {
  const Matrix4& frame = outline_tool_->frame();
  const Ray ray = RayAt(position);
  const Vec3d normal = Normalized(frame.TransformVector({0, 0, 1}));
  const double speed = Dot(ray.direction, normal);
  const double way = Dot(frame.TransformPoint({}) - ray.origin, normal);
  constexpr double kFlattest = 0.02;  // Seen from its edge, nobody can draw on it.
  const auto to_plane = frame.Inverse();
  if (std::abs(speed) < kFlattest * Length(ray.direction) || way / speed < 0 || !to_plane) {
    return std::nullopt;
  }
  const Vec3d world = ray.origin + (ray.direction * (way / speed));
  const Vec3d place = to_plane->TransformPoint(world);
  const Settings& settings = UserSettings::Instance().settings();
  const bool snaps = !Controls::IsSnappingOff(held);
  return OutlineTool::Pointer{
      .place = {place.x, place.y},
      .reach_mm = ReachAt(world),
      .step_mm = settings.snaps_to_grid ? GridStepNow() : settings.snap_distance_mm.value,
      .snaps = snaps};
}

void Viewport::AddOutline(ViewportFrame& frame) const {
  if (const ScenePtr& changed = outline_tool_->scene()) {
    frame.scene = changed;
  }
  if (const auto& hovered = outline_tool_->hovered_face()) {
    AddFeature(frame, *hovered, active_handle_color_);
  }
  if (const auto& area = outline_tool_->area()) {
    frame.highlights.push_back({area, selection_color_});
  }
  frame.outlines.push_back({outline_tool_->axis_line(), active_handle_color_});
  if (outline_tool_->isMaking()) {
    return;
  }
  frame.outlines.push_back({outline_tool_->lines(), selection_color_});
  frame.outlines.push_back(
      {outline_tool_->selected_lines(), active_handle_color_, outline_tool_->corners()});
  if (const auto place = outline_tool_->pointer_place()) {
    frame.outlines.push_back({{}, active_handle_color_, {*place}});
  }
}

void Viewport::zoomToMeshProblem() {
  if (const auto place = mesh_change_tool_ ? mesh_change_tool_->problem_place() : std::nullopt) {
    camera_.TurnToSee(place->facing);
    FitAround(place->bounds);
  }
}

void Viewport::zoomToThickenPlaces() {
  if (const auto place = thicken_tool_ ? thicken_tool_->marked_place() : std::nullopt) {
    camera_.TurnToSee(place->facing);
    FitAround(place->bounds);
  }
}

void Viewport::FitAround(const Bounds& bounds) {
  const double margin = std::max(Length(bounds.size()), 0.5);
  const Vec3d around{margin, margin, margin};
  FitTo({bounds.minimum - around, bounds.maximum + around});
}

void Viewport::ShowMeshFault(const Vec3d& facing) {
  const auto bounds = mesh_edit_tool_ ? mesh_edit_tool_->BoundsToShow() : std::nullopt;
  if (!bounds) {
    return;
  }
  camera_.TurnToSee(facing);
  FitAround(*bounds);
}

void Viewport::FitTo(const Bounds& bounds) {
  anchor_position_.reset();
  camera_.FitTo(bounds, AspectRatio());
  CameraChanged();
}

void Viewport::StopPointing() {
  if (measure_tool_) {
    measure_tool_->setActive(false);
  }
  if (place_tool_) {
    place_tool_->setActive(false);
  }
  if (screw_tool_) {
    screw_tool_->setActive(false);
  }
  if (face_tool_) {
    face_tool_->setActive(false);
  }
  if (edge_tool_) {
    edge_tool_->setActive(false);
  }
  if (thread_tool_) {
    thread_tool_->setActive(false);
  }
  if (face_select_tool_) {
    face_select_tool_->setActive(false);
  }
  if (mesh_edit_tool_) {
    mesh_edit_tool_->setActive(false);
  }
  if (color_tool_) {
    color_tool_->setActive(false);
  }
  if (copy_tool_) {
    copy_tool_->setActive(false);
  }
  if (work_plane_tool_) {
    work_plane_tool_->setActive(false);
  }
  if (text_tool_) {
    text_tool_->setActive(false);
  }
  if (outline_tool_) {
    outline_tool_->setActive(false);
  }
  if (hollow_tool_) {
    hollow_tool_->setActive(false);
  }
  if (simplify_tool_) {
    simplify_tool_->setActive(false);
  }
  if (plugin_tool_) {
    plugin_tool_->setActive(false);
  }
  if (smooth_tool_) {
    smooth_tool_->setActive(false);
  }
  if (offset_tool_) {
    offset_tool_->setActive(false);
  }
  if (thicken_tool_) {
    thicken_tool_->setActive(false);
  }
  if (extrude_tool_) {
    extrude_tool_->setActive(false);
  }
}

template <typename Tool>
void Viewport::SwitchPointing(Tool* tool) {
  if (tool == nullptr) {
    return;
  }
  const bool is_starting = !tool->isActive();
  CancelHandleDrag();
  if (is_starting) {
    SetPicking(Picking::kNone);
    if (IsCombining()) {
      solid_tool_->cancel();
    }
    StopPointing();
  }
  hovered_.reset();
  tool->setActive(is_starting);
}

void Viewport::SwitchPluginTool(const QString& action) {
  if (!plugin_tool_) {
    return;
  }
  // Another tool of a plugin replaces this one.
  const bool is_running = plugin_tool_->isActive() && plugin_tool_->action() == action;
  if (!is_running && !plugin_tool_->Choose(action)) {
    return;
  }
  plugin_tool_->SetTarget(MiddleOnPlate());
  SwitchPointing(plugin_tool_.data());
}

void Viewport::StepToFault(int count) {
  if (mesh_faults_) {
    mesh_faults_->step(count);
  }
}

bool Viewport::EditMesh(std::string_view action) {
  using Kind = MeshEditTool::Kind;
  using Mode = MeshChangeTool::Mode;
  MeshEditTool& tool = *mesh_edit_tool_;
  MeshChangeTool* const change = mesh_change_tool_;
  const auto switch_to = [this, change](Mode mode) {
    if (change != nullptr) {
      CancelHandleDrag();
      hovered_.reset();
      change->setMode(change->mode() == static_cast<int>(mode) ? 0 : static_cast<int>(mode));
    }
  };
  const std::array<std::pair<std::string_view, std::function<void()>>, 41> meanings = {
      {{action::kClearSelection,
        [this, &tool, change] {
          if (handle_drag_) {
            CancelHandleDrag();
          } else if (tool.CancelSweep()) {
            return;
          } else if (change == nullptr || change->mode() == 0 || tool.isWorking()) {
            tool.back();
          } else if (change->isPending() || change->isChoosingEdge()) {
            change->reset();
          } else {
            change->setMode(0);
          }
        }},
       {action::kMoveTool, [&switch_to] { switch_to(Mode::Move); }},
       {action::kRotateTool, [&switch_to] { switch_to(Mode::Rotate); }},
       {action::kScaleTool, [&switch_to] { switch_to(Mode::Scale); }},
       {action::kMeshExtrude, [&switch_to] { switch_to(Mode::Extrude); }},
       {action::kMeshLineUp, [&switch_to] { switch_to(Mode::LineUp); }},
       {action::kMeshMerge, [&switch_to] { switch_to(Mode::Merge); }},
       {action::kMeshAddFaces, [&switch_to] { switch_to(Mode::AddFaces); }},
       {action::kMeshDivide, [&switch_to] { switch_to(Mode::Divide); }},
       {action::kMeshRemesh, [&switch_to] { switch_to(Mode::Remesh); }},
       {action::kMeshSimplify, [&switch_to] { switch_to(Mode::Simplify); }},
       {action::kMeshSmooth, [&switch_to] { switch_to(Mode::Smooth); }},
       {action::kMeshStitch, [&switch_to] { switch_to(Mode::Stitch); }},
       {action::kMeshFillHoles, [&switch_to] { switch_to(Mode::FillHoles); }},
       {action::kMeshTurnFaces, [&switch_to] { switch_to(Mode::TurnFaces); }},
       {action::kMeshRemoveFaulty, [&switch_to] { switch_to(Mode::RemoveFaulty); }},
       {action::kMeshSplitShared, [&switch_to] { switch_to(Mode::SplitShared); }},
       {action::kMeshResolve, [&switch_to] { switch_to(Mode::ResolveCrossings); }},
       {action::kMeshWrap, [&switch_to] { switch_to(Mode::Wrap); }},
       {action::kMeshThicken, [&switch_to] { switch_to(Mode::Thicken); }},
       {action::kMeshNextFault, [this] { StepToFault(1); }},
       {action::kMeshPreviousFault, [this] { StepToFault(-1); }},
       {action::kMeshAllFaults,
        [this] {
          if (mesh_faults_) {
            mesh_faults_->chooseAll();
          }
        }},
       {action::kMeshLasso, [&tool] { tool.setLasso(!tool.hasLasso()); }},
       {action::kMeshSaveSelection, [&tool] { tool.askToSave(); }},
       {action::kSelectAll, [&tool] { tool.selectAll(); }},
       {action::kInvertSelection, [&tool] { tool.invert(); }},
       {action::kDelete, [&tool] { tool.deleteSelected(); }},
       {action::kZoomToSelection,
        [this, &tool] {
          if (const auto bounds = tool.BoundsToShow()) {
            FitTo(*bounds);
          }
        }},
       {action::kMeshVertices, [&tool] { tool.setKind(static_cast<int>(Kind::Vertices)); }},
       {action::kMeshEdges, [&tool] { tool.setKind(static_cast<int>(Kind::Edges)); }},
       {action::kMeshTriangles, [&tool] { tool.setKind(static_cast<int>(Kind::Triangles)); }},
       {action::kMeshShells, [&tool] { tool.setKind(static_cast<int>(Kind::Shells)); }},
       {action::kMeshBrush, [&tool] { tool.ToggleBrush(); }},
       {action::kMeshBrushBigger, [&tool] { tool.setBrushSize(tool.brushSize() * kBrushStep); }},
       {action::kMeshBrushSmaller, [&tool] { tool.setBrushSize(tool.brushSize() / kBrushStep); }},
       {action::kMeshGrow, [&tool] { tool.grow(); }},
       {action::kMeshShrink, [&tool] { tool.shrink(); }},
       {action::kMeshConnected, [&tool] { tool.selectConnected(); }},
       {action::kMeshExtract, [&tool] { tool.askToExtract(); }},
       {action::kMeshLeave, [&tool, change] {
          // What is seen is what stays.
          if (change != nullptr && change->canApply()) {
            change->apply();
          }
          tool.leave();
        }}}};
  const auto found = std::ranges::find(meanings, action,
                                       &std::pair<std::string_view, std::function<void()>>::first);
  if (found == meanings.end()) {
    return false;
  }
  found->second();
  return true;
}

bool Viewport::worksOnSample(const QString& action) {
  const std::string id = action.toStdString();
  const auto info = std::ranges::find(AllActions(), std::string_view(id), &ActionInfo::id);
  if (info == AllActions().end()) {
    return false;
  }
  constexpr std::array kHere = {
      action::kZoomToFit,  action::kZoomToSelection, action::kZoomIn,         action::kZoomOut,
      action::kOrbitLeft,  action::kOrbitRight,      action::kOrbitUp,        action::kOrbitDown,
      action::kPanLeft,    action::kPanRight,        action::kPanUp,          action::kPanDown,
      action::kSelectAll,  action::kInvertSelection, action::kClearSelection, action::kMoveTool,
      action::kRotateTool, action::kScaleTool,       action::kSettle,         action::kDuplicate,
      action::kHide,       action::kShowAll,         action::kIsolate};
  return info->kind != ActionKind::kOnce || std::ranges::find(kHere, id) != kHere.end() ||
         std::ranges::find(kStandardViews, id, &StandardView::action) != std::end(kStandardViews) ||
         std::ranges::any_of(kNudges, [&id](const NudgeAction& nudge) {
           return nudge.action == id || nudge.small_action == id;
         });
}

void Viewport::trigger(const QString& action) {
  if (document_ && document_->is_sample() && !worksOnSample(action)) {
    return;
  }
  std::string id = action.toStdString();
  anchor_position_.reset();
  if (!document_ || document_->selection().empty() || IsCombining() || IsPointing() ||
      IsRepairing()) {
    // There is nothing to move, so the same keys move the view.
    for (const auto& [nudge, pan] : kPansInstead) {
      if (id == nudge) {
        id = pan;
        break;
      }
    }
  }
  if (IsEditingMesh() && EditMesh(id)) {
    return;
  }
  if (id == action::kZoomToFit) {
    zoomToFit();
    return;
  }
  if (id == action::kRename) {
    emit renameRequested();
    return;
  }
  if (document_ && id == action::kZoomToSelection) {
    if (const auto bounds = document_->arranged_scene()->WorldBounds(document_->selection())) {
      FitTo(*bounds);
    }
    return;
  }
  if (document_ && id == action::kSelectAll) {
    document_->selectAll();
    return;
  }
  if (document_ && id == action::kInvertSelection) {
    document_->invertSelection();
    return;
  }
  if (document_ && id == action::kClearSelection) {
    if (picking_ != Picking::kNone) {
      SetPicking(Picking::kNone);
    } else if (handle_drag_) {
      CancelHandleDrag();
    } else if (IsRepairing()) {
      repair_tool_->cancel();
    } else if (IsCombining()) {
      solid_tool_->cancel();
    } else if (IsPlacing()) {
      place_tool_->back();
    } else if (IsMakingScrewHoles()) {
      screw_tool_->back();
    } else if (IsMovingFace()) {
      face_tool_->back();
    } else if (IsRoundingEdges()) {
      edge_tool_->back();
    } else if (IsMakingThreads()) {
      thread_tool_->back();
    } else if (IsColoring() && color_tool_->CancelStroke()) {
      // The button may still be down.
    } else if (IsColoring() && color_tool_->isSampling()) {
      color_tool_->setSampling(false);
    } else if (IsSelectingFaces()) {
      face_select_tool_->back();
    } else if (IsColoring()) {
      color_tool_->setActive(false);
    } else if (IsCopying()) {
      copy_tool_->back();
    } else if (IsChoosingPlane()) {
      work_plane_tool_->back();
    } else if (IsPlacingText()) {
      text_tool_->back();
    } else if (IsOutlining()) {
      outline_tool_->back();
    } else if (IsHollowing()) {
      hollow_tool_->setActive(false);
    } else if (IsSimplifying()) {
      simplify_tool_->setActive(false);
    } else if (IsUsingPlugin()) {
      plugin_tool_->setActive(false);
    } else if (IsSmoothing()) {
      smooth_tool_->setActive(false);
    } else if (IsOffsetting()) {
      offset_tool_->setActive(false);
    } else if (IsThickening()) {
      thicken_tool_->setActive(false);
    } else if (IsExtruding()) {
      extrude_tool_->setActive(false);
    } else if (IsMeasuring()) {
      // First what was clicked goes, and then the tool.
      if (measure_tool_->clicked().empty()) {
        measure_tool_->setActive(false);
      } else {
        measure_tool_->clear();
      }
    } else {
      document_->clearSelection();
    }
    return;
  }
  if (IsOutlining() && id == action::kDelete) {
    outline_tool_->removeSelected();
    return;
  }
  if (id == action::kRepair) {
    if (repair_tool_) {
      EndOtherTools();
      repair_tool_->start();
    }
    return;
  }
  constexpr std::array kToolActions = {
      action::kMerge,       action::kSubtract,   action::kIntersect,       action::kSplit,
      action::kCutHoles,    action::kMeasure,    action::kPlaceAgainst,    action::kScrewHole,
      action::kJoin,        action::kMoveFace,   action::kMakeCopies,      action::kWorkPlane,
      action::kTextOnFace,  action::kHollow,     action::kSimplify,        action::kSmooth,
      action::kExtrudeDown, action::kColor,      action::kSubtractFromAll, action::kSelectFaces,
      action::kEditMesh,    action::kThicken,    action::kPaintBrush,      action::kOutline,
      action::kOffset,      action::kRoundEdges, action::kThread};
  if (IsRepairing() &&
      (IsPluginTool(id) || std::ranges::find(kToolActions, id) != kToolActions.end())) {
    if (repair_tool_->is_working()) {
      return;
    }
    repair_tool_->cancel();
  }
  constexpr std::array kModes = {
      std::pair(action::kMerge, SolidTool::Mode::kMerge),
      std::pair(action::kSubtract, SolidTool::Mode::kSubtract),
      std::pair(action::kSubtractFromAll, SolidTool::Mode::kSubtractFromAll),
      std::pair(action::kIntersect, SolidTool::Mode::kIntersect),
      std::pair(action::kSplit, SolidTool::Mode::kSplit),
      std::pair(action::kCutHoles, SolidTool::Mode::kCutHoles),
      std::pair(action::kJoin, SolidTool::Mode::kJoin)};
  for (const auto& [mode_action, mode] : kModes) {
    if (id == mode_action) {
      if (solid_tool_) {
        CancelHandleDrag();
        solid_tool_->Start(mode);
        if (IsCombining()) {
          StopPointing();
        }
      }
      return;
    }
  }
  if (id == action::kMeasure) {
    SwitchPointing(measure_tool_.data());
    return;
  }
  if (id == action::kPlaceAgainst) {
    SwitchPointing(place_tool_.data());
    return;
  }
  if (id == action::kScrewHole) {
    SwitchPointing(screw_tool_.data());
    return;
  }
  if (id == action::kMoveFace) {
    SwitchPointing(face_tool_.data());
    return;
  }
  if (id == action::kPaintBrush && color_tool_) {
    constexpr auto kBrush = static_cast<int>(ColorTool::Target::Brush);
    if (IsColoring() && color_tool_->target() != kBrush) {
      color_tool_->setTarget(kBrush);
      return;
    }
    color_tool_->setTarget(kBrush);
    SwitchPointing(color_tool_.data());
    if (IsColoring()) {
      setPaintLayer(static_cast<int>(PaintLayer::kColors));
    }
    return;
  }
  if (IsPainting() && (id == action::kMeshBrushBigger || id == action::kMeshBrushSmaller)) {
    ChangeBrushSize(id == action::kMeshBrushBigger ? kBrushStep : 1 / kBrushStep);
    return;
  }
  if (id == action::kColor) {
    if (color_tool_ && !IsColoring() &&
        color_tool_->target() == static_cast<int>(ColorTool::Target::Brush)) {
      color_tool_->setTarget(static_cast<int>(ColorTool::Target::Object));
    }
    SwitchPointing(color_tool_.data());
    if (IsColoring()) {
      setPaintLayer(static_cast<int>(PaintLayer::kColors));  // Otherwise it wouldn't be seen.
    }
    return;
  }
  if (id == action::kSelectFaces) {
    SwitchPointing(face_select_tool_.data());
    if (IsSelectingFaces()) {
      setPaintLayer(static_cast<int>(PaintLayer::kColors));  // They can be colored.
    }
    return;
  }
  if (id == action::kEditMesh) {
    SwitchPointing(mesh_edit_tool_.data());
    return;
  }
  if (id == action::kMakeCopies) {
    SwitchPointing(copy_tool_.data());
    return;
  }
  if (id == action::kWorkPlane) {
    SwitchPointing(work_plane_tool_.data());
    return;
  }
  if (id == action::kOutline) {
    SwitchPointing(outline_tool_.data());
    return;
  }
  if (id == action::kTextOnFace) {
    SwitchPointing(text_tool_.data());
    return;
  }
  if (id == action::kHollow) {
    SwitchPointing(hollow_tool_.data());
    return;
  }
  if (IsPluginTool(id)) {
    SwitchPluginTool(action);
    return;
  }
  if (id == action::kSimplify) {
    SwitchPointing(simplify_tool_.data());
    return;
  }
  if (id == action::kSmooth) {
    SwitchPointing(smooth_tool_.data());
    return;
  }
  if (id == action::kThread) {
    SwitchPointing(thread_tool_.data());
    return;
  }
  if (id == action::kRoundEdges) {
    SwitchPointing(edge_tool_.data());
    return;
  }
  if (id == action::kOffset) {
    SwitchPointing(offset_tool_.data());
    return;
  }
  if (id == action::kThicken) {
    SwitchPointing(thicken_tool_.data());
    return;
  }
  if (id == action::kExtrudeDown) {
    SwitchPointing(extrude_tool_.data());
    return;
  }
  if (id == action::kCheckFit) {
    if (fit_tool_) {
      fit_tool_->setActive(!fit_tool_->isActive());
    }
    return;
  }
  if (id == action::kOverhangs) {
    if (overhang_tool_) {
      overhang_tool_->setActive(!overhang_tool_->isActive());
      if (thin_wall_tool_) {
        thin_wall_tool_->setActive(false);  // Both mark with the same color.
      }
    }
    return;
  }
  if (id == action::kThinWalls) {
    if (thin_wall_tool_) {
      thin_wall_tool_->setActive(!thin_wall_tool_->isActive());
      if (overhang_tool_) {
        overhang_tool_->setActive(false);
      }
    }
    return;
  }
  if (id == action::kBalance) {
    if (balance_tool_) {
      balance_tool_->setActive(!balance_tool_->isActive());
    }
    return;
  }
  if (id == action::kSection) {
    if (section_) {
      CancelHandleDrag();
      section_->setActive(!section_->isActive());
    }
    return;
  }
  for (const auto& [tool_action, tool] : kTools) {
    if (id == tool_action) {
      setArrangeTool(static_cast<int>(tool));
      return;
    }
  }
  if (Arrange(id)) {
    return;
  }
  for (const StandardView& view : kStandardViews) {
    if (id == view.action) {
      camera_.azimuth_degrees = view.azimuth;
      camera_.elevation_degrees = view.elevation;
      zoomToFit();
      return;
    }
  }
  UserSettings& settings = UserSettings::Instance();
  if (id == action::kSmoothShading) {
    settings.setSmoothShading(!settings.smoothShading());
    return;
  }
  if (id == action::kSwitchProjection) {
    settings.setOrthographic(!settings.orthographic());
    return;
  }
  if (id == action::kSwitchMode) {
    settings.setDesignMode(!settings.designMode());
    return;
  }
  if (id == action::kNextPainting) {
    const auto next = paint_layers_.upper_bound(paint_layer_);
    setPaintLayer(static_cast<int>(next == paint_layers_.end() ? PaintLayer::kColors : *next));
    return;
  }
  if (id == action::kDimensions) {
    settings.setShowDimensions(!settings.showDimensions());
    return;
  }
  if (id == action::kSnapToObjects) {
    settings.setSnapsToObjects(!settings.snapsToObjects());
    return;
  }
  if (id == action::kSnapToGrid) {
    settings.setSnapsToGrid(!settings.snapsToGrid());
    return;
  }
  if (id == action::kPlaceOrigin) {
    if (document_ && settings.designMode()) {
      SetPicking(Picking::kOrigin);
    }
    return;
  }
  for (const auto& [style_action, style] : kStyles) {
    if (id == style_action) {
      settings.setViewStyle(static_cast<int>(style));
      return;
    }
  }
  const Vec3d anchor = MiddleOfView();
  const Vec3d orbit_anchor = OrbitCenterNow();
  const double step = height() * kPanStep;
  const double turn = height() * kOrbitStep / kDegreesPerHeight;
  if (id == action::kZoomIn || id == action::kZoomOut) {
    Zoom(id == action::kZoomIn ? kZoomStep : 1 / kZoomStep, anchor);
  } else if (id == action::kOrbitLeft) {
    Move(action::kOrbit, {-turn, 0}, orbit_anchor);
  } else if (id == action::kOrbitRight) {
    Move(action::kOrbit, {turn, 0}, orbit_anchor);
  } else if (id == action::kOrbitUp) {
    Move(action::kOrbit, {0, -turn}, orbit_anchor);
  } else if (id == action::kOrbitDown) {
    Move(action::kOrbit, {0, turn}, orbit_anchor);
  } else if (id == action::kPanLeft) {
    // The view goes there, so the model goes the other way.
    Move(action::kPan, {step, 0}, anchor);
  } else if (id == action::kPanRight) {
    Move(action::kPan, {-step, 0}, anchor);
  } else if (id == action::kPanUp) {
    Move(action::kPan, {0, step}, anchor);
  } else if (id == action::kPanDown) {
    Move(action::kPan, {0, -step}, anchor);
  }
}

bool Viewport::event(QEvent* event) {
  if (event->type() == QEvent::NativeGesture) {
    const auto& gesture = static_cast<const QNativeGestureEvent&>(*event);
    if (gesture.gestureType() == Qt::ZoomNativeGesture &&
        Controls::ActionForPinch(gesture.modifiers()) == action::kZoom) {
      const double factor = std::clamp(1 + gesture.value(), 0.5, 2.0);
      Zoom(Reversed(ControlOptions().reverse_zoom, factor), AnchorAt(gesture.position()));
      return true;
    }
  }
  return QQuickRhiItem::event(event);
}

void Viewport::mousePressEvent(QMouseEvent* event) {
  // The first button counts until it is released.
  if (press_) {
    return;
  }
  // A number that was being typed is finished first.
  forceActiveFocus(Qt::MouseFocusReason);
  press_ = {
      .button = event->button(),
      .held_keys = event->modifiers(),
      .start = event->position(),
      .position = event->position(),
      .drag_action = Controls::ActionForDrag(event->button(), event->modifiers()).value_or(""),
      .handle = std::nullopt};
  // Handles are dragged with the button that selects, whatever keys are held.
  if (Controls::IsHandleButton(event->button())) {
    press_->handle = HandleUnder(event->position());
  }
  if (!press_->handle && IsBrushing()) {
    const auto action = Controls::ActionForDrag(event->button(), event->modifiers(), true);
    if (action == action::kMeshBrushAdd || action == action::kMeshBrushRemove) {
      // Beside the mesh, the drag means the same as without the brush.
      press_->is_sweep = mesh_edit_tool_->StartSweep(
          camera_, Size(), section_ ? section_->cut() : std::optional<Cut>(),
          {event->position().x(), event->position().y()}, action == action::kMeshBrushRemove);
    }
  }
  if (!press_->handle && IsPainting()) {
    const auto action = Controls::ActionForDrag(event->button(), event->modifiers(), true);
    if (action == action::kMeshBrushAdd || action == action::kMeshBrushRemove) {
      // Beside everything, the drag means the same as without the brush.
      if (const auto hit = PickFrom(RayAt(event->position())); hit && !hit->is_on_cut) {
        press_->is_stroke = true;
        color_tool_->StartStroke(*hit, action == action::kMeshBrushRemove);
      }
    }
  }
  if (document_ && IsOutlining() && Controls::IsHandleButton(event->button())) {
    const auto pointer = PointerOnOutline(event->position(), event->modifiers());
    press_->is_outline = pointer && outline_tool_->Press(*pointer);
  }
  MoveBrush(event->position());
}

void Viewport::mouseMoveEvent(QMouseEvent* event) {
  if (press_ && press_->is_outline) {
    press_->position = event->position();
    if (IsOutlining()) {
      outline_tool_->Hover(PointerOnOutline(event->position(), event->modifiers()));
    }
    return;
  }
  if (press_ && press_->is_stroke) {
    if (IsPainting()) {
      PaintAlong(press_->position, event->position());
    }
    press_->position = event->position();
    MoveBrush(event->position());
    return;
  }
  if (press_ && press_->is_sweep) {
    mesh_edit_tool_->SweepTo({event->position().x(), event->position().y()});
    MoveBrush(event->position());
    return;
  }
  if (!press_ || (press_->drag_action.empty() && !press_->handle)) {
    return;
  }
  const bool is_same_drag = press_->is_drag;
  if (!press_->is_drag) {
    const QPointF moved = event->position() - press_->start;
    if (moved.manhattanLength() < QGuiApplication::styleHints()->startDragDistance()) {
      return;
    }
    press_->is_drag = true;
    if (press_->handle) {
      StartHandleDrag(*press_->handle, press_->start);
    }
  }
  if (press_->handle) {
    MoveHandle(event->position(), event->modifiers());
    return;
  }
  if (!is_same_drag) {
    anchor_ = AnchorFor(press_->drag_action, press_->start);
  }
  if (press_->drag_action == action::kSelectBox && IsEditingMesh() && mesh_edit_tool_->hasLasso()) {
    DrawLasso(press_->start, event->position());
  } else if (press_->drag_action == action::kSelectBox) {
    SetSelectionBox(QRectF(press_->start, event->position()).normalized());
  } else {
    MoveByPointer(press_->drag_action, event->position() - press_->position, anchor_);
  }
  press_->position = event->position();
}

void Viewport::mouseReleaseEvent(QMouseEvent* event) {
  if (!press_ || event->button() != press_->button) {
    return;
  }
  const Press press = *press_;
  press_.reset();
  if (press.is_outline) {
    if (IsOutlining()) {
      if (const auto pointer = PointerOnOutline(event->position(), event->modifiers())) {
        outline_tool_->Release(*pointer);
      } else {
        outline_tool_->EndDrag();
      }
    }
  } else if (press.is_sweep) {
    if (mesh_edit_tool_) {
      mesh_edit_tool_->FinishSweep();
    }
  } else if (press.is_stroke) {
    if (color_tool_) {
      color_tool_->FinishStroke();
    }
  } else if (!press.is_drag) {
    Click(press);
  } else if (press.handle) {
    FinishHandleDrag();
    SetHovered(HandleUnder(event->position()));
  } else if (!lasso_.empty()) {
    SelectInLasso();
  } else if (press.drag_action == action::kSelectBox && document_ && !IsCombining() &&
             (!IsPointing() || IsMeasuring() || IsEditingMesh())) {
    const double w = std::max(width(), 1.0);
    const double h = std::max(height(), 1.0);
    SelectInBox({.left = selection_box_.left() / w,
                 .top = selection_box_.top() / h,
                 .right = selection_box_.right() / w,
                 .bottom = selection_box_.bottom() / h});
  }
  SetSelectionBox({});
  ForgetLasso();
  anchor_position_.reset();
  MoveBrush(event->position());
}

void Viewport::DrawLasso(const QPointF& start, const QPointF& position) {
  constexpr double kSmallestStep = 2;
  if (lasso_.empty()) {
    lasso_.push_back(start);
  }
  if ((position - lasso_.back()).manhattanLength() >= kSmallestStep) {
    lasso_.push_back(position);
    emit lassoChanged();
  }
}

void Viewport::ForgetLasso() {
  if (!lasso_.empty()) {
    lasso_.clear();
    emit lassoChanged();
  }
}

void Viewport::SelectInLasso() {
  if (!IsEditingMesh()) {
    return;
  }
  if (mesh_change_tool_ && mesh_change_tool_->isPending()) {
    mesh_change_tool_->RefuseClick();
    return;
  }
  const double w = std::max(width(), 1.0);
  const double h = std::max(height(), 1.0);
  std::vector<ViewSpot> outline;
  outline.reserve(static_cast<std::size_t>(lasso_.size()));
  for (const QPointF& point : lasso_) {
    outline.push_back({.x = point.x() / w, .y = point.y() / h});
  }
  mesh_edit_tool_->SelectInside(camera_, AspectRatio(), outline,
                                section_ ? section_->cut() : std::optional<Cut>());
}

void Viewport::SelectInBox(const ViewBox& box) {
  if (IsEditingMesh() && mesh_change_tool_ && mesh_change_tool_->isPending()) {
    mesh_change_tool_->RefuseClick();
    return;
  }
  if (IsEditingMesh()) {
    mesh_edit_tool_->SelectInside(camera_, AspectRatio(), box,
                                  section_ ? section_->cut() : std::optional<Cut>());
    return;
  }
  const Scene& scene = *document_->scene();
  document_->SetSelection(FindInside(scene, camera_, AspectRatio(), box, document_->Hidden(scene)));
}

void Viewport::mouseDoubleClickEvent(QMouseEvent* event) {
  // Comes after the second press.
  if (press_ && press_->button == event->button()) {
    press_->is_double_click = true;
  }
}

void Viewport::mouseUngrabEvent() {
  if (press_ && press_->is_sweep && mesh_edit_tool_) {
    mesh_edit_tool_->FinishSweep();
  }
  if (press_ && press_->is_stroke && color_tool_) {
    color_tool_->FinishStroke();
  }
  if (press_ && press_->is_outline && outline_tool_) {
    outline_tool_->EndDrag();
  }
  press_.reset();
  CancelHandleDrag();
  SetSelectionBox({});
  ForgetLasso();
  anchor_position_.reset();
}

void Viewport::hoverMoveEvent(QHoverEvent* event) {
  if (IsPairing() || hovered_opening_) {
    HoverOpening(event->position());
  }
  if (IsPointing()) {
    // Only when the pointer rests, since looking for what is there takes time.
    hover_position_ = event->position();
    hover_timer_.start();
  }
  if (IsOutlining() && !press_) {
    outline_tool_->Hover(PointerOnOutline(event->position(), event->modifiers()));
  }
  if (!press_) {
    SetHovered(HandleUnder(event->position()));
  }
  MoveBrush(event->position());
  // The item behind this one may need it too.
  QQuickRhiItem::hoverMoveEvent(event);
}

void Viewport::hoverLeaveEvent(QHoverEvent* event) {
  hover_position_.reset();
  MoveBrush(std::nullopt);
  if (IsMeasuring()) {
    measure_tool_->Hover(std::nullopt, 0);
  }
  if (IsPlacing()) {
    place_tool_->Hover(std::nullopt);
  }
  if (IsMakingScrewHoles()) {
    screw_tool_->Hover(std::nullopt, 0);
  }
  if (IsMovingFace()) {
    face_tool_->Hover(std::nullopt);
  }
  if (IsRoundingEdges()) {
    edge_tool_->Hover(std::nullopt, 0);
  }
  if (IsMakingThreads()) {
    thread_tool_->Hover(std::nullopt, 0);
  }
  if (IsSelectingFaces()) {
    face_select_tool_->Hover(std::nullopt);
  }
  if (IsEditingMesh()) {
    mesh_edit_tool_->Hover(std::nullopt);
  }
  if (IsColoring()) {
    color_tool_->Hover(std::nullopt);
  }
  if (IsHollowing()) {
    hollow_tool_->Hover(std::nullopt);
  }
  if (IsCopying()) {
    copy_tool_->Hover(std::nullopt);
  }
  if (IsChoosingPlane()) {
    work_plane_tool_->Hover(std::nullopt);
  }
  if (IsPlacingText()) {
    text_tool_->Hover(std::nullopt);
  }
  if (IsOutlining()) {
    outline_tool_->Hover(std::nullopt);
    outline_tool_->HoverFace(std::nullopt);
  }
  HoverOpening(std::nullopt);
  if (!press_) {
    SetHovered(std::nullopt);
  }
  QQuickRhiItem::hoverLeaveEvent(event);
}

ViewSize Viewport::Size() const { return {std::max(width(), 1.0), std::max(height(), 1.0)}; }

Frames Viewport::ToolFrames() const {
  ArrangeOptions options = document_->arrange_options();
  if (tool_ == ArrangeTool::kMove) {
    options.pivot = Pivot::kSelection;  // Moving has no pivot.
  }
  return MakeFrames(*document_->arranged_scene(), document_->selection(), options);
}

void Viewport::UpdateHandleFrame() {
  handle_frame_.reset();
  if (document_) {
    if (const Frames frames = ToolFrames(); !frames.empty()) {
      handle_frame_ = frames.begin()->second;
    }
  }
  update();
}

std::vector<HandleLine> Viewport::Handles() const {
  if (HasPlane()) {
    // An arrow to move it, and two rings to turn it.
    const Matrix4 frame = PlaneFrame();
    const double length = HandleLength(camera_, frame.TransformPoint({}), Size());
    std::vector<HandleLine> lines = MakeHandles(ArrangeTool::kMove, camera_, frame, length);
    std::erase_if(lines, [](const HandleLine& line) { return line.handle != Handle::kZ; });
    for (const HandleLine& line : MakeHandles(ArrangeTool::kRotate, camera_, frame, length)) {
      if (line.handle != Handle::kZ) {
        lines.push_back(line);
      }
    }
    return lines;
  }
  if (IsMovingFace() && face_tool_->hasFace()) {
    const Matrix4 frame = face_tool_->HandleFrame();
    std::vector<HandleLine> lines =
        MakeHandles(ArrangeTool::kMove, camera_, frame,
                    HandleLength(camera_, frame.TransformPoint({}), Size()));
    std::erase_if(lines, [](const HandleLine& line) { return line.handle != Handle::kZ; });
    return lines;
  }
  if (IsChangingMesh()) {
    return MeshHandles();
  }
  if (IsCombining() || IsPointing() || IsRepairing()) {
    return {};
  }
  if (!handle_frame_ || picking_ != Picking::kNone) {
    return {};
  }
  Matrix4 frame = *handle_frame_;
  if (handle_drag_) {
    frame = frame * Matrix4::Translation(handle_drag_->movement());
  }
  const double length = HandleLength(camera_, frame.TransformPoint({}), Size());
  std::vector<HandleLine> lines = MakeHandles(tool_, camera_, frame, length);
  if (handle_drag_) {
    // Only the one that is used.
    std::erase_if(lines,
                  [this](const HandleLine& line) { return line.handle != handle_drag_->handle(); });
  }
  return lines;
}

std::vector<HandleLine> Viewport::MeshHandles() const {
  using Mode = MeshChangeTool::Mode;
  const auto mode = static_cast<Mode>(mesh_change_tool_->mode());
  Matrix4 frame = mesh_change_tool_->HandleFrame();
  std::vector<HandleLine> lines;
  if (mode == Mode::Extrude) {
    // An arrow that says how far, and two rings to turn it.
    const double length = HandleLength(camera_, frame.TransformPoint({}), Size());
    lines = MakeHandles(ArrangeTool::kMove, camera_, frame, length);
    std::erase_if(lines, [](const HandleLine& line) { return line.handle != Handle::kZ; });
    for (const HandleLine& line : MakeHandles(ArrangeTool::kRotate, camera_, frame, length)) {
      if (line.handle != Handle::kZ) {
        lines.push_back(line);
      }
    }
  } else {
    const auto tool = static_cast<ArrangeTool>(static_cast<int>(mode) - 1);
    if (handle_drag_) {
      frame = frame * Matrix4::Translation(handle_drag_->movement());
    }
    lines =
        MakeHandles(tool, camera_, frame, HandleLength(camera_, frame.TransformPoint({}), Size()));
  }
  if (handle_drag_) {
    std::erase_if(lines,
                  [this](const HandleLine& line) { return line.handle != handle_drag_->handle(); });
  }
  return lines;
}

std::optional<Handle> Viewport::HandleUnder(const QPointF& position) const {
  return HandleAt(Handles(), camera_, Size(), position.x(), position.y());
}

QPointF Viewport::handlePosition(int handle) const {
  for (const HandleLine& line : Handles()) {
    if (static_cast<int>(line.handle) == handle) {
      const Vec3d middle = line.from + (line.to - line.from) * 0.6;
      if (const auto place =
              camera_.Seen(camera_.ViewMatrix().TransformPoint(middle), AspectRatio())) {
        return {place->x * width(), place->y * height()};
      }
    }
  }
  return {};
}

void Viewport::SetHovered(std::optional<Handle> handle) {
  if (handle != hovered_) {
    hovered_ = handle;
    update();
  }
}

void Viewport::setArrangeTool(int tool) {
  const auto chosen = static_cast<ArrangeTool>(std::clamp(tool, 0, 2));
  if (chosen != tool_) {
    CancelHandleDrag();
    tool_ = chosen;
    hovered_.reset();
    UpdateHandleFrame();
    emit arrangeToolChanged();
  }
}

void Viewport::StartHandleDrag(Handle handle, const QPointF& position) {
  if (HasPlane()) {
    drag_frames_.clear();
    drag_plane_ = PlaneFrame();
    handle_drag_.emplace(handle == Handle::kZ ? ArrangeTool::kMove : ArrangeTool::kRotate, handle,
                         drag_plane_, HandleLength(camera_, drag_plane_.TransformPoint({}), Size()),
                         RayAt(position));
    hovered_ = handle;
    return;
  }
  if (IsMovingFace()) {
    const Matrix4 frame = face_tool_->HandleFrame();
    face_drag_start_ = face_tool_->distance();
    handle_drag_.emplace(ArrangeTool::kMove, handle, frame,
                         HandleLength(camera_, frame.TransformPoint({}), Size()), RayAt(position));
    hovered_ = handle;
    return;
  }
  if (IsChangingMesh()) {
    using Mode = MeshChangeTool::Mode;
    const auto mode = static_cast<Mode>(mesh_change_tool_->mode());
    mesh_drag_start_ = mesh_change_tool_->HandleFrame();
    mesh_distance_start_ = mesh_change_tool_->distance();
    const ArrangeTool tool = mode != Mode::Extrude
                                 ? static_cast<ArrangeTool>(static_cast<int>(mode) - 1)
                             : handle == Handle::kZ ? ArrangeTool::kMove
                                                    : ArrangeTool::kRotate;
    handle_drag_.emplace(tool, handle, mesh_drag_start_,
                         HandleLength(camera_, mesh_drag_start_.TransformPoint({}), Size()),
                         RayAt(position));
    hovered_ = handle;
    return;
  }
  if (document_ && handle_frame_) {
    const Matrix4 frame = *handle_frame_;
    drag_frames_ = ToolFrames();
    handle_drag_.emplace(tool_, handle, frame,
                         HandleLength(camera_, frame.TransformPoint({}), Size()), RayAt(position));
    hovered_ = handle;
    FindLevelsToSnapTo();
  }
}

void Viewport::MoveHandle(const QPointF& position, Qt::KeyboardModifiers held) {
  if (!handle_drag_ || !document_) {
    return;
  }
  const Settings& settings = UserSettings::Instance().settings();
  Snapping snapping;
  if (!Controls::IsSnappingOff(held)) {
    snapping = {.distance_mm = settings.snap_distance_mm.value,
                .angle_degrees = settings.snap_angle_degrees.value,
                .scale = 0.01,
                .grid = settings.snaps_to_grid ? GridToSnapTo() : std::nullopt,
                .others = ObjectsToSnapTo()};
  }
  HandleDrag moved = *handle_drag_;
  if (IsChangingMesh()) {
    MoveMeshHandle(moved, position, snapping);
    return;
  }
  if (IsMovingFace()) {
    MoveFaceHandle(moved, position, snapping);
    return;
  }
  moved.MoveTo(RayAt(position), snapping);
  if (HasPlane()) {
    MovePlane(moved);
    return;
  }
  std::optional<Scene> scene =
      TransformedIn(*document_->arranged_scene(), drag_frames_, moved.Change(proportional_));
  if (scene) {
    scene = document_->WithArranged(*std::move(scene));
  }
  if (!scene) {
    return;
  }
  handle_drag_ = moved;
  preview_ = std::make_shared<const Scene>(*std::move(scene));
  UpdateDimensionLabels();
  ShowDragText(moved);
  update();
}

void Viewport::ShowDragText(const HandleDrag& moved) {
  const UserSettings& user = UserSettings::Instance();
  const Vec3d& movement = moved.movement();
  switch (moved.tool()) {
    case ArrangeTool::kMove:
      SetDragText((moved.handle() == Handle::kPlate
                       ? tr("%1, %2 %3")
                             .arg(user.LengthNumber(movement.x), user.LengthNumber(movement.y),
                                  user.unitName())
                       : user.LengthText(movement.x + movement.y + movement.z)));
      break;
    case ArrangeTool::kRotate:
      SetDragText(tr("%1°").arg(UserSettings::FormatNumber(moved.angle(), 1)));
      break;
    case ArrangeTool::kScale:
      SetDragText(tr("%1%").arg(UserSettings::FormatNumber(moved.factor() * 100, 1)));
      break;
  }
}

void Viewport::MoveMeshHandle(HandleDrag moved, const QPointF& position, Snapping snapping) {
  MeshChangeTool& tool = *mesh_change_tool_;
  // Those are for whole objects.
  snapping.grid.reset();
  snapping.others.reset();
  moved.MoveTo(RayAt(position), snapping);
  handle_drag_ = moved;
  ShowDragText(moved);
  if (static_cast<MeshChangeTool::Mode>(tool.mode()) != MeshChangeTool::Mode::Extrude) {
    tool.Drag(mesh_drag_start_, moved.Change(tool.isProportional()));
  } else if (moved.tool() == ArrangeTool::kMove) {
    tool.setDistance(mesh_distance_start_ + moved.movement().z);
    SetDragText(UserSettings::Instance().LengthText(tool.distance()));
  } else {
    tool.SetDirection((mesh_drag_start_ * moved.Change(false)).TransformVector({0, 0, 1}));
  }
}

void Viewport::MoveFaceHandle(HandleDrag moved, const QPointF& position, Snapping snapping) {
  // Those only fit the axes of the world.
  snapping.grid.reset();
  snapping.others.reset();
  moved.MoveTo(RayAt(position), snapping);
  handle_drag_ = moved;
  face_tool_->setDistance(face_drag_start_ + moved.movement().z);
  SetDragText(UserSettings::Instance().LengthText(face_tool_->distance()));
}

std::optional<Snapping::Grid> Viewport::GridToSnapTo() const {
  const std::optional<Bounds>& bounds = document_->selection_bounds();
  if (HasPlane() || !bounds || document_->usesObjectAxes()) {
    return std::nullopt;
  }
  if (const auto& on_plane = document_->bounds_on_plane()) {
    return Snapping::Grid{*on_plane, {}, GridStepNow()};
  }
  return Snapping::Grid{*bounds, document_->ZeroNear(bounds->center()), GridStepNow()};
}

void Viewport::FindLevelsToSnapTo() {
  snap_levels_.reset();
  ++drag_number_;
  if (tool_ != ArrangeTool::kMove || document_->usesObjectAxes() || document_->hasWorkPlane() ||
      !UserSettings::Instance().snapsToObjects()) {
    return;
  }
  const ScenePtr scene = document_->scene();
  Selection left_out = document_->Hidden(*scene);
  left_out.insert(document_->selection().begin(), document_->selection().end());
  constexpr qint64 kFewTriangles = 200000;
  if (document_->triangleCount() <= kFewTriangles) {
    snap_levels_ = std::make_shared<const SnapLevels>(FindSnapLevels(*scene, left_out));
    return;
  }
  RunInBackground<std::shared_ptr<const SnapLevels>>(
      this,
      [scene, left_out] {
        return std::make_shared<const SnapLevels>(FindSnapLevels(*scene, left_out));
      },
      [this, number = drag_number_](const std::shared_ptr<const SnapLevels>& levels) {
        if (handle_drag_ && number == drag_number_) {
          snap_levels_ = levels;
        }
      });
}

std::optional<Snapping::Others> Viewport::ObjectsToSnapTo() const {
  const std::optional<Bounds>& bounds = document_->selection_bounds();
  if (HasPlane() || !snap_levels_ || !bounds) {
    return std::nullopt;
  }
  return Snapping::Others{snap_levels_.get(), *bounds, ReachAt(bounds->center())};
}

void Viewport::AddSnaps(ViewportFrame& frame) const {
  const std::optional<Bounds>& bounds = document_->selection_bounds();
  if (!handle_drag_ || !snap_levels_ || !bounds) {
    return;
  }
  const Vec3d& movement = handle_drag_->movement();
  const Bounds moved{bounds->minimum + movement, bounds->maximum + movement};
  for (const Axis axis : {Axis::kX, Axis::kY, Axis::kZ}) {
    const auto& snap = handle_drag_->snaps().at(static_cast<std::size_t>(axis));
    if (!snap) {
      continue;
    }
    // A frame around both, in the plane where they are in line.
    const Bounds both = moved.MergedWith(snap_levels_->others[snap->level.other]);
    const Vec3d along = Direction(axis);
    const Vec3d first = Direction(axis == Axis::kX ? Axis::kY : Axis::kX);
    const Vec3d second = Direction(axis == Axis::kZ ? Axis::kY : Axis::kZ);
    const auto corner = [&](const Vec3d& a, const Vec3d& b) {
      return along * snap->level.place + first * Dot(a, first) + second * Dot(b, second);
    };
    const Vec3d& low = both.minimum;
    const Vec3d& high = both.maximum;
    const std::array corners = {corner(low, low), corner(high, low), corner(high, high),
                                corner(low, high)};
    Outline outline{{}, active_handle_color_};
    for (std::size_t i = 0; i < corners.size(); ++i) {
      outline.lines.push_back({corners.at(i), corners.at((i + 1) % corners.size())});
    }
    frame.outlines.push_back(std::move(outline));
  }
}

void Viewport::AddChecks(ViewportFrame& frame) const {
  // While something else is shown than the document, these would be at the wrong places.
  if (frame.scene != document_->scene()) {
    return;
  }
  constexpr float kAlpha = 0.45F;
  const auto see_through = [](QColor color) {
    color.setAlphaF(kAlpha);
    return color;
  };
  if (fit_tool_ && fit_tool_->isActive()) {
    if (const auto& surface = fit_tool_->near_places()) {
      frame.highlights.push_back({surface, see_through(crossing_color_)});
    }
    if (const auto& surface = fit_tool_->overlaps()) {
      frame.highlights.push_back({surface, see_through(hole_color_)});
    }
  }
  if (thin_wall_tool_ && thin_wall_tool_->places()) {
    QColor color = overhang_color_;
    color.setAlphaF(0.6F);  // The shape below can still be seen.
    frame.highlights.push_back({thin_wall_tool_->places(), color});
  }
  if (balance_tool_ && balance_tool_->isActive()) {
    for (const BalanceTool::Entry& entry : balance_tool_->entries()) {
      if (!entry.balance) {
        continue;
      }
      const Balance& balance = *entry.balance;
      const Vec3d foot{balance.center.x, balance.center.y, balance_tool_->ground()};
      Outline outline{{}, balance.falls() ? hole_color_ : active_handle_color_, {balance.center}};
      if (balance.is_on_ground) {
        outline.lines.push_back({balance.center, foot});
        for (std::size_t i = 0; i < balance.base.size(); ++i) {
          outline.lines.push_back({balance.base[i], balance.base[(i + 1) % balance.base.size()]});
        }
      }
      frame.outlines.push_back(std::move(outline));
    }
  }
}

void Viewport::MovePlane(const HandleDrag& moved) {
  if (handle_drag_ && moved.Change(false) != handle_drag_->Change(false)) {
    handle_drag_ = moved;
    SetPlaneFrame(drag_plane_ * moved.Change(false));
  }
}

void Viewport::FinishHandleDrag() {
  if (!handle_drag_) {
    return;
  }
  if (HasPlane() || IsMovingFace() || IsEditingMesh()) {
    handle_drag_.reset();
    // Extruding goes on until it is applied, as its numbers are often changed afterwards.
    if (IsChangingMesh() && static_cast<MeshChangeTool::Mode>(mesh_change_tool_->mode()) !=
                                MeshChangeTool::Mode::Extrude) {
      mesh_change_tool_->apply();
    }
    SetDragText({});
    update();
    return;
  }
  const Matrix4 change = handle_drag_->Change(proportional_);
  const Frames frames = std::move(drag_frames_);
  CancelHandleDrag();
  if (document_) {
    const std::array names = {tr("Move"), tr("Rotate"), tr("Scale")};
    document_->TransformInFrames(frames, change, names.at(static_cast<std::size_t>(tool_)));
  }
}

void Viewport::CancelHandleDrag() {
  if (handle_drag_) {
    handle_drag_.reset();
    snap_levels_.reset();
    if (HasPlane()) {
      SetPlaneFrame(drag_plane_);
    } else if (IsMovingFace()) {
      face_tool_->setDistance(face_drag_start_);
    } else if (IsChangingMesh()) {
      mesh_change_tool_->reset();
    }
    preview_.reset();
    UpdateDimensionLabels();
    SetDragText({});
    update();
  }
}

void Viewport::SetDragText(const QString& text) {
  if (text != drag_text_) {
    drag_text_ = text;
    emit dragTextChanged();
  }
}

bool Viewport::Arrange(std::string_view action) {
  const auto nudge = std::ranges::find_if(kNudges, [action](const NudgeAction& entry) {
    return entry.action == action || entry.small_action == action;
  });
  const bool is_nudge = nudge != kNudges.end();
  const std::array<std::pair<std::string_view, std::function<void()>>, 22> simple = {
      {{action::kSettle, [this] { document_->settleSelection(); }},
       {action::kArrange, [this] { document_->arrangeOnPlates(); }},
       {action::kAddPlate, [this] { document_->addPlate(); }},
       {action::kDuplicate, [this] { document_->duplicateSelection(); }},
       {action::kDelete, [this] { document_->deleteSelection(); }},
       {action::kCut, [this] { document_->cutSelection(); }},
       {action::kCopy, [this] { document_->copySelection(); }},
       {action::kPaste, [this] { document_->paste(); }},
       {action::kGroup, [this] { document_->groupSelection(); }},
       {action::kUngroup, [this] { document_->ungroupSelection(); }},
       {action::kSeparate, [this] { document_->separateSelection(); }},
       {action::kMoveUp, [this] { document_->moveInList(-1); }},
       {action::kMoveDown, [this] { document_->moveInList(1); }},
       {action::kLock, [this] { document_->lockSelection(); }},
       {action::kUnlockAll, [this] { document_->unlockAll(); }},
       {action::kHide, [this] { document_->hideSelection(); }},
       {action::kInsertText, [this] { document_->AddText(MiddleOnPlate()); }},
       {action::kShowAll, [this] { document_->showAll(); }},
       {action::kIsolate, [this] { document_->isolateSelection(); }},
       {action::kSwitchAxes,
        [this] { document_->setUsesObjectAxes(!document_->usesObjectAxes()); }},
       {action::kLayFace,
        [this] {
          SetPicking(picking_ == Picking::kFace || document_->objectCount() == 0 ? Picking::kNone
                                                                                 : Picking::kFace);
        }},
       {action::kPlacePivot, [this] { SetPicking(Picking::kPivot); }}}};
  const auto found =
      std::ranges::find(simple, action, &std::pair<std::string_view, std::function<void()>>::first);
  constexpr std::array kMirrors = {action::kMirrorX, action::kMirrorY, action::kMirrorZ};
  // In the order of PrimitiveShape.
  constexpr std::array<std::string_view, kPrimitiveShapeCount> kInserts = {
      action::kInsertBox,     action::kInsertCylinder,    action::kInsertCone,
      action::kInsertPyramid, action::kInsertSphere,      action::kInsertWedge,
      action::kInsertPrism,   action::kInsertTetrahedron, action::kInsertTorus,
      action::kInsertTube};
  constexpr std::array<std::string_view, kPrimitiveShapeCount> kHoles = {
      action::kHoleBox,    action::kHoleCylinder, action::kHoleCone,  action::kHolePyramid,
      action::kHoleSphere, action::kHoleWedge,    action::kHolePrism, action::kHoleTetrahedron,
      action::kHoleTorus,  action::kHoleTube};
  // For each axis, the sides in the order of AlignSide.
  constexpr std::array kAligns = {action::kAlignLeft,   action::kAlignMiddleX, action::kAlignRight,
                                  action::kAlignFront,  action::kAlignMiddleY, action::kAlignBack,
                                  action::kAlignBottom, action::kAlignMiddleZ, action::kAlignTop};
  constexpr std::array kPushes = {
      std::pair(action::kPushLeft, Vec3d{-1, 0, 0}),  std::pair(action::kPushRight, Vec3d{1, 0, 0}),
      std::pair(action::kPushFront, Vec3d{0, -1, 0}), std::pair(action::kPushBack, Vec3d{0, 1, 0}),
      std::pair(action::kPushDown, Vec3d{0, 0, -1}),  std::pair(action::kPushUp, Vec3d{0, 0, 1})};
  for (const auto& [push, direction] : kPushes) {
    if (action == push) {
      if (document_) {
        document_->PushSelection(direction);
      }
      return true;
    }
  }
  constexpr std::array kEvenly = {action::kEqualGapsX, action::kEqualGapsY, action::kEqualGapsZ};
  const auto align = std::ranges::find(kAligns, action);
  const auto evenly = std::ranges::find(kEvenly, action);
  const auto insert = std::ranges::find(kInserts, action);
  const auto hole = std::ranges::find(kHoles, action);
  const auto mirror = std::ranges::find(kMirrors, action);
  if (!is_nudge && mirror == kMirrors.end() && insert == kInserts.end() && hole == kHoles.end() &&
      align == kAligns.end() && evenly == kEvenly.end() && found == simple.end()) {
    return false;
  }
  if (!document_) {
    return true;
  }
  if (is_nudge) {
    Nudge(nudge->right, nudge->back, nudge->up, action == nudge->small_action);
  } else if (mirror != kMirrors.end()) {
    document_->mirrorSelection(static_cast<int>(mirror - kMirrors.begin()));
  } else if (align != kAligns.end()) {
    const auto number = static_cast<int>(align - kAligns.begin());
    document_->alignSelection(number / 3, number % 3);
  } else if (evenly != kEvenly.end()) {
    document_->spaceSelectionEvenly(static_cast<int>(evenly - kEvenly.begin()));
  } else if (insert != kInserts.end()) {
    document_->AddPrimitive(static_cast<PrimitiveShape>(insert - kInserts.begin()),
                            MiddleOnPlate());
  } else if (hole != kHoles.end()) {
    document_->InsertHole(static_cast<PrimitiveShape>(hole - kHoles.begin()));
  } else {
    found->second();
  }
  return true;
}

void Viewport::Nudge(double right, double back, double up, bool is_small) {
  const double snap = UserSettings::Instance().snapDistance();
  const double step = (snap > 0 ? snap : 1) * (is_small ? 0.1 : 1);
  // Along the axis of the plate that is nearest to that side of the view.
  const Matrix4 turn =
      RotationAround(Axis::kZ, std::round(camera_.azimuth_degrees / 90) * 90, Vec3d{});
  document_->TransformSelection(
      Matrix4::Translation(turn.TransformVector({right * step, back * step, up * step})),
      tr("Move"));
}

void Viewport::SetPicking(Picking picking) {
  if (picking != picking_) {
    CancelHandleDrag();
    picking_ = picking;
    hovered_.reset();
    UpdateCursor();
    update();
    emit pickingChanged();
  }
}

void Viewport::PickAt(const QPointF& position) {
  const Ray ray = RayAt(position);
  const std::optional<PickHit> hit = PickFrom(ray);
  if (picking_ == Picking::kFace && hit) {
    SetPicking(Picking::kNone);
    document_->LayOnFace(hit->instance, hit->normal);
  } else if (picking_ == Picking::kPivot) {
    // Beside the objects, a point of the plate.
    const double distance = ray.direction.z != 0 ? -ray.origin.z / ray.direction.z : 0;
    if (hit || distance > 0) {
      SetPicking(Picking::kNone);
      document_->UsePivotPoint(hit ? hit->point : ray.origin + ray.direction * distance);
    }
  } else if (picking_ == Picking::kOrigin) {
    const Vec3d spot = hit ? PreciseSpot(*hit)
                           : OnPlateHeight(position.x() / std::max(width(), 1.0),
                                           position.y() / std::max(height(), 1.0));
    SetPicking(Picking::kNone);
    document_->PlaceOrigin(spot);
  }
}

Vec3d Viewport::PreciseSpot(const PickHit& hit) const {
  const Scene& scene = *document_->scene();
  const auto object = std::ranges::find(scene.objects, hit.instance.object, &Object::id);
  if (hit.is_on_cut || object == scene.objects.end() || hit.part >= object->parts.size()) {
    return hit.point;
  }
  const Part& part = object->parts[hit.part];
  const Matrix4 world =
      scene.WorldTransform(object->instances.at(hit.instance.index)) * part.transform;
  Vec3d nearest = hit.point;
  double distance = ReachAt(hit.point);
  for (const std::uint32_t index : part.mesh->triangles()[hit.triangle]) {
    const Vec3d corner = world.TransformPoint(ToDouble(part.mesh->vertices()[index]));
    if (Length(corner - hit.point) < distance) {
      nearest = corner;
      distance = Length(corner - hit.point);
    }
  }
  return nearest;
}

bool Viewport::IsHelper(const PickHit& hit) const {
  const auto& objects = document_->scene()->objects;
  const auto object = std::ranges::find(objects, hit.instance.object, &Object::id);
  return object != objects.end() && hit.part < object->parts.size() &&
         object->parts[hit.part].role != PartRole::kNormal;
}

void Viewport::Click(const Press& press) {
  // A second click that means nothing special is like any other.
  auto action = press.is_double_click
                    ? Controls::ActionForDoubleClick(press.button, press.held_keys, IsEditingMesh())
                    : std::nullopt;
  if (!action) {
    action = Controls::ActionForClick(press.button, press.held_keys, IsEditingMesh());
  }
  if (document_ && picking_ != Picking::kNone && Controls::IsHandleButton(press.button)) {
    PickAt(press.start);
    return;
  }
  if (document_ && IsMeasuring() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      measure_tool_->Click(*hit, ReachAt(hit->point));
    }
    return;
  }
  if (document_ && IsPlacing() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      place_tool_->Click(*hit);
    }
    return;
  }
  if (document_ && IsMakingScrewHoles() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      screw_tool_->Click(*hit, ReachAt(hit->point));
    }
    return;
  }
  if (document_ && IsMakingThreads() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      thread_tool_->Click(*hit, ReachAt(hit->point));
    }
    return;
  }
  if (document_ && IsRoundingEdges() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      edge_tool_->Click(*hit, ReachAt(hit->point));
    }
    return;
  }
  if (document_ && IsChoosingPlane() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      work_plane_tool_->Click(*hit);
    }
    return;
  }
  if (document_ && IsOutlining() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      outline_tool_->ClickFace(*hit);
    }
    return;
  }
  if (document_ && IsPlacingText() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      text_tool_->Click(*hit);
    }
    return;
  }
  if (document_ && IsHollowing() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      hollow_tool_->Click(*hit);
    }
    return;
  }
  if (document_ && IsCopying() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      copy_tool_->Click(*hit);
    }
    return;
  }
  if (document_ && IsSelectingFaces() &&
      (action == action::kToggleSelected || Controls::IsHandleButton(press.button))) {
    face_select_tool_->Click(PickFrom(RayAt(press.start)), action == action::kToggleSelected);
    return;
  }
  if (document_ && IsEditingMesh() &&
      (action == action::kToggleSelected || action == action::kSelect)) {
    ClickMesh(PickFrom(RayAt(press.start)), action == action::kToggleSelected);
    return;
  }
  if (document_ && IsColoring() && Controls::IsHandleButton(press.button)) {
    if (const auto hit = PickFrom(RayAt(press.start))) {
      color_tool_->Click(*hit);
    }
    return;
  }
  if (document_ && IsMovingFace() && Controls::IsHandleButton(press.button)) {
    // A click on the arrow does nothing.
    const auto hit = press.handle ? std::nullopt : PickFrom(RayAt(press.start));
    if (hit) {
      face_tool_->Click(*hit);
    }
    return;
  }
  if (IsPairing() && Controls::IsHandleButton(press.button)) {
    if (const auto opening = OpeningUnder(press.start)) {
      solid_tool_->ClickOpening(*opening);
      return;
    }
  }
  if (!document_ || !action) {
    return;
  }
  const QString id = QString::fromUtf8(action->data(), static_cast<qsizetype>(action->size()));
  if (Controls::viewActions().contains(id)) {
    trigger(id);
    return;
  }
  if (Controls::windowActions().contains(id)) {
    emit windowActionRequested(id);
    return;
  }
  if (IsCombining()) {
    return;  // A stray click shouldn't end that.
  }
  const std::optional<PickHit> hit = PickFrom(RayAt(press.start));
  if (*action == action::kSelect) {
    if (hit && document_->selection() == Selection{hit->instance} && IsHelper(*hit)) {
      // A second click takes a hole or a modifier by itself.
      document_->SelectPart(hit->instance, hit->part);
    } else {
      document_->SetSelection(hit ? Selection{hit->instance} : Selection{});
    }
  } else if (*action == action::kToggleSelected && hit) {
    document_->ToggleSelected(hit->instance);
  }
}

void Viewport::SetSelectionBox(const QRectF& box) {
  if (box != selection_box_) {
    selection_box_ = box;
    emit selectionBoxChanged();
  }
}

void Viewport::wheelEvent(QWheelEvent* event) {
  const ScrollKind kind = ScrollInput::Instance().KindOf(*event);
  const auto action =
      Controls::ActionForScrolling(kind, event->modifiers(), IsBrushing() || IsPainting());
  if (press_ || !action) {
    event->ignore();
    return;
  }
  // One notch of a usual wheel is 120.
  const double notches = event->angleDelta().y() / 120.0;
  if (*action == action::kMeshBrushSize) {
    // With some held keys, some systems turn the wheel sideways.
    const double turned = notches != 0 ? notches : event->angleDelta().x() / 120.0;
    ChangeBrushSize(std::pow(kBrushStep, std::clamp(turned, -10.0, 10.0)));
    return;
  }
  if (*action == action::kZoom) {
    const double factor = std::pow(kZoomStep, std::clamp(notches, -10.0, 10.0));
    Zoom(Reversed(ControlOptions().reverse_zoom, factor), AnchorAt(event->position()));
  } else {
    // Not every system says how far the fingers moved.
    constexpr double kPointsPerStep = 100 / 120.0;
    const QPointF distance = kind == ScrollKind::kWheel ? QPointF(event->angleDelta()) / 8
                             : event->pixelDelta().isNull()
                                 ? QPointF(event->angleDelta()) * kPointsPerStep
                                 : QPointF(event->pixelDelta());
    MoveByPointer(*action, distance, AnchorFor(*action, event->position()));
  }
}

double Viewport::AspectRatio() const { return width() / std::max(height(), 1.0); }

Ray Viewport::RayAt(const QPointF& position) const {
  return camera_.RayThrough(position.x() / std::max(width(), 1.0),
                            position.y() / std::max(height(), 1.0), AspectRatio());
}

Vec3d Viewport::PointAt(const QPointF& position) const {
  const Ray ray = RayAt(position);
  if (document_) {
    if (const auto hit = PickFrom(ray)) {
      return hit->point;
    }
  }
  return camera_.AtTargetDepth(ray);
}

Vec3d Viewport::MiddleOnPlate() const { return OnPlateHeight(0.5, 0.5); }

Vec3d Viewport::OnPlateHeight(double x, double y) const {
  const bool is_design = document_ && DocumentModel::IsDesign();
  const double ground = is_design ? document_->origin().z : 0;
  const Ray ray = camera_.RayThrough(x, y, AspectRatio());
  const double distance = ray.direction.z != 0 ? (ground - ray.origin.z) / ray.direction.z : -1;
  const Vec3d point = ray.origin + ray.direction * distance;
  // Near the horizon, a small movement of the pointer would be a very large one there.
  constexpr double kFarthest = 10;
  if (distance > 0 &&
      (!is_design || Length(point - camera_.target) < kFarthest * camera_.distance_mm)) {
    return point;
  }
  return is_design ? Vec3d{camera_.target.x, camera_.target.y, ground} : camera_.target;
}

QPointF Viewport::spotAt(const QPointF& position) const {
  Vec3d spot = MiddleOnPlate();
  if (document_ && contains(position) && width() > 0 && height() > 0) {
    const Scene& scene = *document_->scene();
    const Vec3d point = OnPlateHeight(position.x() / width(), position.y() / height());
    if (DocumentModel::IsDesign()) {
      return {point.x, point.y};
    }
    const Vec3d from_corner = point - scene.PlateOrigin(NearestPlate(scene, point));
    if (from_corner.x >= 0 && from_corner.x <= scene.bed.width_mm && from_corner.y >= 0 &&
        from_corner.y <= scene.bed.depth_mm) {
      spot = point;
    }
  }
  return {spot.x, spot.y};
}

Vec3d Viewport::AnchorAt(const QPointF& position) {
  if (anchor_position_ != position) {
    anchor_ = PointAt(position);
    anchor_position_ = position;
  }
  return anchor_;
}

Vec3d Viewport::AnchorFor(std::string_view action, const QPointF& position) {
  if (action == action::kOrbit && ControlOptions().orbit_center == OrbitCenter::kView) {
    return MiddleOfView();
  }
  if (document_ && action == action::kOrbit &&
      ControlOptions().orbit_center == OrbitCenter::kSelectionThenPointer) {
    if (const auto selected = document_->arranged_scene()->WorldBounds(document_->selection())) {
      return selected->center();
    }
  }
  return AnchorAt(position);
}

Vec3d Viewport::OrbitCenterNow() { return AnchorFor(action::kOrbit, {width() / 2, height() / 2}); }

void Viewport::Orbit(double azimuth_change_degrees, double elevation_change_degrees,
                     const Vec3d& center) {
  anchor_position_.reset();
  camera_.Orbit(azimuth_change_degrees, elevation_change_degrees, center);
  CameraChanged();
}

void Viewport::TurnTo(const CubeSpot& spot, const Vec3d& center) {
  anchor_position_.reset();
  mulciber::TurnTo(camera_, spot, center);
  CameraChanged();
}

Vec3d Viewport::MiddleOfView() const { return PointAt({width() / 2, height() / 2}); }

void Viewport::MoveByPointer(std::string_view action, const QPointF& change, const Vec3d& anchor) {
  const ControlSettings& controls = ControlOptions();
  QPointF directed = change;
  if (action == action::kOrbit) {
    directed.rx() *= controls.reverse_orbit_horizontal ? -1 : 1;
    directed.ry() *= controls.reverse_orbit_vertical ? -1 : 1;
  } else if (action == action::kPan ? controls.reverse_pan : controls.reverse_zoom) {
    directed = -directed;
  }
  Move(action, directed, anchor);
}

void Viewport::Zoom(double factor, const Vec3d& anchor) {
  camera_.Zoom(std::pow(factor, ControlOptions().zoom_speed), anchor);
  CameraChanged();
}

void Viewport::Move(std::string_view action, const QPointF& distance, const Vec3d& anchor) {
  const double view_height = std::max(height(), 1.0);
  if (action == action::kZoom) {
    Zoom(std::pow(2.0, -distance.y() / view_height * 4), anchor);
    return;
  }
  const ControlSettings& controls = ControlOptions();
  const QPointF change =
      distance * (action == action::kOrbit ? controls.orbit_speed : controls.pan_speed);
  if (action == action::kOrbit) {
    // The model follows the pointer.
    camera_.Orbit(-change.x() / view_height * kDegreesPerHeight,
                  change.y() / view_height * kDegreesPerHeight, anchor);
  } else if (action == action::kPan) {
    camera_.Pan(change.x() / std::max(width(), 1.0), change.y() / view_height, AspectRatio(),
                anchor);
    // The anchor moved, so it is no longer under a pointer that stayed.
    anchor_position_.reset();
  }
  CameraChanged();
}

void Viewport::CameraChanged() {
  if (mesh_change_tool_) {
    mesh_change_tool_->SetViewDirection(Normalized(RayAt({width() / 2, height() / 2}).direction) *
                                        -1);
  }
  update();
  emit azimuthChanged();
  emit cameraChanged();
  emit measureSpotChanged();
}

void Viewport::AddMeshEditing(ViewportFrame& frame) const {
  if (!mesh_edit_tool_->isEditing()) {
    return;
  }
  const EditedPart& place = mesh_edit_tool_->place();
  frame.edited = {{.copy = place.copy, .part = place.part}};
  if (mesh_change_tool_ && !mesh_change_tool_->arrow().empty()) {
    frame.outlines.push_back({mesh_change_tool_->arrow(), active_handle_color_});
  }
  if (const ScenePtr changed = mesh_change_tool_ ? mesh_change_tool_->preview() : nullptr) {
    frame.scene = changed;
    if (const auto& look = mesh_change_tool_->look()) {
      frame.highlights.push_back(
          {{look, &look->facets}, selection_color_, {look, &look->lines}, {look, &look->points}});
    }
    return;
  }
  if (mesh_change_tool_ && mesh_change_tool_->isChoosingEdge()) {
    frame.outlines.push_back({mesh_change_tool_->hovered_edge().lines, active_handle_color_});
  }
  if (const auto& look = mesh_change_tool_ ? mesh_change_tool_->look() : nullptr) {
    // Where it could not be done.
    frame.highlights.push_back(
        {{look, &look->facets}, selection_color_, {look, &look->lines}, {look, &look->points}});
  } else if (mesh_edit_tool_->facets()) {
    frame.highlights.push_back({mesh_edit_tool_->facets(), selection_color_,
                                mesh_edit_tool_->lines(), mesh_edit_tool_->points()});
  }
  const ElementLook& hovered = mesh_edit_tool_->hovered_look();
  frame.outlines.push_back({hovered.lines, active_handle_color_, hovered.points});
}

ViewportFrame Viewport::frame() const {
  ViewportFrame result;
  result.scene = ShownScene();
  result.normals = normal_cache_.normals();
  result.handles = Handles();
  result.active_handle = hovered_;
  result.x_axis_color = x_axis_color_;
  result.y_axis_color = y_axis_color_;
  result.z_axis_color = z_axis_color_;
  result.active_handle_color = active_handle_color_;
  result.camera = camera_;
  result.background_color = background_color_;
  const PlateSettings& plates = UserSettings::Instance().settings().plates;
  result.grid_color =
      plates.color.text.empty() ? grid_color_ : QColor(QString::fromStdString(plates.color.text));
  result.plate_look = {.shows_grid = plates.show_grid,
                       .grid_step_mm = plates.grid_step.mm,
                       .shows_height = plates.show_height};
  if (ShowsEndlessGrid()) {
    const GroundSettings& ground = UserSettings::Instance().settings().ground;
    const bool is_fixed = ground.step.mm > 0;
    result.ground = {
        .frame = GridFrame(),
        .replaces_plates = DocumentModel::IsDesign(),
        .shows_grid = ground.show_grid,
        .shows_front_grid = ground.show_front_grid && !document_->hasWorkPlane(),
        .shows_side_grid = ground.show_side_grid && !document_->hasWorkPlane(),
        .shows_axes = ground.show_axes,
        .step_mm = is_fixed ? ground.step.mm : UserSettings::Instance().unitMillimeters(),
        .has_smaller_steps = !is_fixed};
    result.grid_color = grid_color_;
    if (ground.show_origin) {
      result.outlines.push_back({{}, active_handle_color_, {GridFrame().TransformPoint({})}});
    }
  }
  result.object_color = object_color_;
  result.paint_layer = paint_layer_;
  result.unpainted_color = unpainted_color_;
  result.here_color = here_color_;
  result.not_here_color = not_here_color_;
  result.selection_color = selection_color_;
  result.edge_color = edge_color_;
  result.style = UserSettings::Instance().settings().view_style;
  result.negative_color = negative_color_;
  result.hole_color = hole_color_;
  result.crowded_edge_color = crowded_edge_color_;
  result.crossing_color = crossing_color_;
  if (document_) {
    result.selection = document_->selection();
    if (const auto& part = document_->selected_part()) {
      // Only the part has a box.
      const InstanceId copy = *result.selection.begin();
      const auto alone = WithOnlyPart(*result.scene, copy, *part);
      if (const auto bounds = alone ? alone->WorldBounds(result.selection) : std::nullopt) {
        result.boxes.push_back({*bounds, selection_color_});
      }
      result.selection.clear();
    }
    if (show_faults_ && !IsCombining() && !DocumentModel::IsDesign()) {
      AddPlateFaults(result);
    }
    result.reports = document_->reports();
    result.shows_faults = show_faults_;
  }
  if (window() != nullptr) {
    result.pixels_per_point = static_cast<float>(window()->effectiveDevicePixelRatio());
  }
  if (document_ && overhang_tool_ && overhang_tool_->isActive()) {
    result.overhangs = {.degrees = UserSettings::Instance().overhangAngle(),
                        .ground_mm = document_->GroundHeight(),
                        .color = overhang_color_};
  }
  if (IsCombining()) {
    AddCombining(result);
  }
  if (section_) {
    result.cut = section_->cut();
    if (plane_use() == PlaneUse::kSection) {
      result.outlines.push_back({ClosedLine(section_->PlaneOutline()), cutter_color_});
    }
  }
  if (UserSettings::Instance().showDimensions() && !IsEditingMesh()) {
    AddDimensions(result);
  }
  if (IsMeasuring()) {
    AddMeasuring(result);
  }
  if (IsPlacing()) {
    AddPlacing(result);
  }
  if (IsMakingScrewHoles()) {
    if (const auto& hovered = screw_tool_->hovered()) {
      AddFeature(result, *hovered, active_handle_color_);
    }
    if (const ScenePtr& preview = screw_tool_->preview()) {
      result.scene = preview;
    }
  }
  if (IsCopying()) {
    if (const auto& hovered = copy_tool_->hovered()) {
      AddFeature(result, *hovered, active_handle_color_);
    }
    if (const ScenePtr& preview = copy_tool_->preview()) {
      result.scene = preview;
    }
    if (const auto& place = copy_tool_->place()) {
      AddFeature(result, *place, cutter_color_);
    }
  }
  if (IsSelectingFaces()) {
    if (const auto& surface = face_select_tool_->surface()) {
      result.highlights.push_back({surface, selection_color_, face_select_tool_->border()});
    }
    if (const auto& area = face_select_tool_->hovered_area()) {
      result.outlines.push_back({area->outline, active_handle_color_});
    }
  }
  if (IsEditingMesh()) {
    AddMeshEditing(result);
  }
  if (IsColoring()) {
    if (const ScenePtr& painted = color_tool_->stroke_scene()) {
      result.scene = painted;
    }
    if (const auto& area = color_tool_->hovered_area()) {
      result.outlines.push_back({area->outline, active_handle_color_});
    }
    if (const auto bounds = color_tool_->HoveredBounds()) {
      result.boxes.push_back({*bounds, active_handle_color_});
    }
  }
  if (IsMovingFace()) {
    if (const auto& hovered = face_tool_->hovered()) {
      AddFeature(result, *hovered, active_handle_color_);
    }
    if (const ScenePtr& preview = face_tool_->preview()) {
      result.scene = preview;
    }
    if (const auto& face = face_tool_->face()) {
      AddFeature(result, *face, cutter_color_);
    }
  }
  if (IsChoosingPlane()) {
    if (const auto& hovered = work_plane_tool_->hovered()) {
      AddFeature(result, *hovered, active_handle_color_);
    }
  }
  if (IsHollowing()) {
    if (const auto& hovered = hollow_tool_->hovered()) {
      AddFeature(result, *hovered, active_handle_color_);
    }
    if (const ScenePtr& preview = hollow_tool_->preview()) {
      result.scene = preview;
    }
  }
  if (IsUsingPlugin()) {
    if (const ScenePtr preview = plugin_tool_->preview()) {
      result.scene = preview;
    }
  }
  if (IsSimplifying()) {
    if (const ScenePtr preview = simplify_tool_->preview()) {
      result.scene = preview;
    }
  }
  if (IsThickening()) {
    if (const ScenePtr preview = thicken_tool_->preview()) {
      result.scene = preview;
    }
    result.outlines.push_back({thicken_tool_->arrows(), active_handle_color_});
    if (const auto marked = thicken_tool_->marked()) {
      result.highlights.push_back({marked, selection_color_, thicken_tool_->marked_border()});
    }
  }
  if (IsSmoothing()) {
    if (const ScenePtr preview = smooth_tool_->preview()) {
      result.scene = preview;
    }
  }
  if (IsMakingThreads()) {
    if (const auto& hovered = thread_tool_->hovered()) {
      AddFeature(result, *hovered, active_handle_color_);
    }
    if (const ScenePtr& preview = thread_tool_->preview()) {
      result.scene = preview;
    }
  }
  if (IsRoundingEdges()) {
    if (const ScenePtr& preview = edge_tool_->preview()) {
      result.scene = preview;
    }
    result.outlines.push_back({edge_tool_->chosen(), cutter_color_});
    result.outlines.push_back({edge_tool_->faulty(), hole_color_});
    result.outlines.push_back({edge_tool_->hovered(), active_handle_color_});
  }
  if (IsOffsetting()) {
    if (const ScenePtr preview = offset_tool_->preview()) {
      result.scene = preview;
    }
  }
  if (IsExtruding()) {
    if (const ScenePtr preview = extrude_tool_->preview()) {
      result.scene = preview;
    }
  }
  if (IsOutlining()) {
    AddOutline(result);
  }
  if (IsPlacingText()) {
    if (const auto& hovered = text_tool_->hovered()) {
      AddFeature(result, *hovered, active_handle_color_);
    }
  }
  if (document_) {
    AddSnaps(result);
    AddChecks(result);
  }
  if (IsRepairing()) {
    AddRepair(result);
  }
  if (document_) {
    result.hidden = document_->Hidden(*result.scene);
  }
  return result;
}

QQuickRhiItemRenderer* Viewport::createRenderer() {
  // Qt takes ownership.
  return CreateViewportRenderer().release();
}

}  // namespace mulciber
