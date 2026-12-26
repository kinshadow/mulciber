#include "viewport.h"

#include <QGuiApplication>
#include <QHoverEvent>
#include <QLocale>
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
#include <string>
#include <utility>

#include "controls.h"
#include "core/document/organize.h"
#include "core/view/pick.h"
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

// Turns zooming in into zooming out, and back.
double Reversed(bool reversed, double factor) { return reversed ? 1 / factor : factor; }

}  // namespace

Viewport::Viewport(QQuickItem* parent) : QQuickRhiItem(parent) {
  camera_.FitTo(Scene().PlateBounds(), 1.5);
  setSampleCount(4);
  setAcceptedMouseButtons(Qt::AllButtons);
  setAcceptHoverEvents(true);
  connect(this, &Viewport::colorsChanged, this, &QQuickItem::update);
  connect(this, &Viewport::showFaultsChanged, this, &QQuickItem::update);
  connect(this, &Viewport::arrangeToolChanged, this, &QQuickItem::update);
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &Viewport::SettingsChanged);
  SettingsChanged();
}

void Viewport::SettingsChanged() {
  camera_.projection = UserSettings::Instance().settings().projection;
  anchor_position_.reset();
  update();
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
      update();
    });
    connect(document_, &DocumentModel::opened, this, [this] {
      SetPicking(Picking::kNone);
      zoomToFit();
      LogWhenShown();
    });
  }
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
  }
  update();
  emit solidToolChanged();
}

bool Viewport::HasPlane() const {
  return solid_tool_ && solid_tool_->mode() == static_cast<int>(SolidTool::Mode::kSplit);
}

void Viewport::AddCombining(ViewportFrame& frame) const {
  if (const ScenePtr result = solid_tool_->preview()) {
    frame.scene = result;
  }
  // The boxes show what goes in, since it may no longer be in the scene.
  frame.selection.clear();
  for (const Bounds& bounds : solid_tool_->BaseBounds()) {
    frame.boxes.push_back({bounds, selection_color_});
  }
  for (const Bounds& bounds : solid_tool_->OtherBounds()) {
    frame.boxes.push_back({bounds, cutter_color_});
  }
  if (HasPlane()) {
    Outline plane{{}, cutter_color_};
    const std::vector<Vec3d> corners = solid_tool_->PlaneOutline();
    for (std::size_t i = 0; i < corners.size(); ++i) {
      plane.lines.push_back({corners[i], corners[(i + 1) % corners.size()]});
    }
    frame.outlines.push_back(std::move(plane));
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
    // With some of what is around it, so that it can be recognized.
    const double margin = std::max(Length(place->size()), 0.5);
    const Vec3d around{margin, margin, margin};
    FitTo({place->minimum - around, place->maximum + around});
  }
}

void Viewport::FitTo(const Bounds& bounds) {
  anchor_position_.reset();
  camera_.FitTo(bounds, AspectRatio());
  CameraChanged();
}

void Viewport::trigger(const QString& action) {
  std::string id = action.toStdString();
  anchor_position_.reset();
  if (!document_ || document_->selection().empty() || IsCombining()) {
    // There is nothing to move, so the same keys move the view.
    for (const auto& [nudge, pan] : kPansInstead) {
      if (id == nudge) {
        id = pan;
        break;
      }
    }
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
    if (const auto bounds = document_->scene()->WorldBounds(document_->selection())) {
      FitTo(*bounds);
    }
    return;
  }
  if (document_ && id == action::kSelectAll) {
    document_->selectAll();
    return;
  }
  if (document_ && id == action::kClearSelection) {
    if (picking_ != Picking::kNone) {
      SetPicking(Picking::kNone);
    } else if (handle_drag_) {
      CancelHandleDrag();
    } else if (IsCombining()) {
      solid_tool_->cancel();
    } else {
      document_->clearSelection();
    }
    return;
  }
  constexpr std::array kModes = {std::pair(action::kMerge, SolidTool::Mode::kMerge),
                                 std::pair(action::kSubtract, SolidTool::Mode::kSubtract),
                                 std::pair(action::kIntersect, SolidTool::Mode::kIntersect),
                                 std::pair(action::kSplit, SolidTool::Mode::kSplit)};
  for (const auto& [mode_action, mode] : kModes) {
    if (id == mode_action) {
      if (solid_tool_) {
        CancelHandleDrag();
        solid_tool_->Start(mode);
      }
      return;
    }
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
  if (id == action::kSwitchProjection) {
    settings.setOrthographic(!settings.orthographic());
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
}

void Viewport::mouseMoveEvent(QMouseEvent* event) {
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
  if (press_->drag_action == action::kSelectBox) {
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
  if (!press.is_drag) {
    Click(press);
  } else if (press.handle) {
    FinishHandleDrag();
    SetHovered(HandleUnder(event->position()));
  } else if (press.drag_action == action::kSelectBox && document_ && !IsCombining()) {
    const double w = std::max(width(), 1.0);
    const double h = std::max(height(), 1.0);
    document_->SetSelection(FindInside(*document_->scene(), camera_, AspectRatio(),
                                       {.left = selection_box_.left() / w,
                                        .top = selection_box_.top() / h,
                                        .right = selection_box_.right() / w,
                                        .bottom = selection_box_.bottom() / h},
                                       document_->Hidden(*document_->scene())));
  }
  SetSelectionBox({});
  anchor_position_.reset();
}

void Viewport::mouseDoubleClickEvent(QMouseEvent* event) {
  // Comes after the second press.
  if (press_ && press_->button == event->button()) {
    press_->is_double_click = true;
  }
}

void Viewport::mouseUngrabEvent() {
  press_.reset();
  CancelHandleDrag();
  SetSelectionBox({});
  anchor_position_.reset();
}

void Viewport::hoverMoveEvent(QHoverEvent* event) {
  if (!press_) {
    SetHovered(HandleUnder(event->position()));
  }
  // The item behind this one may need it too.
  QQuickRhiItem::hoverMoveEvent(event);
}

void Viewport::hoverLeaveEvent(QHoverEvent* event) {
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
  return MakeFrames(*document_->scene(), document_->selection(), options);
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
    const Matrix4 frame = solid_tool_->plane_frame();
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
  if (IsCombining()) {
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
    drag_plane_ = solid_tool_->plane_frame();
    handle_drag_.emplace(handle == Handle::kZ ? ArrangeTool::kMove : ArrangeTool::kRotate, handle,
                         drag_plane_, HandleLength(camera_, drag_plane_.TransformPoint({}), Size()),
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
                .scale = 0.01};
  }
  HandleDrag moved = *handle_drag_;
  moved.MoveTo(RayAt(position), snapping);
  if (HasPlane()) {
    MovePlane(moved);
    return;
  }
  std::optional<Scene> scene =
      TransformedIn(*document_->scene(), drag_frames_, moved.Change(proportional_));
  if (!scene) {
    return;
  }
  handle_drag_ = moved;
  preview_ = std::make_shared<const Scene>(*std::move(scene));
  const QLocale locale;
  const auto number = [&locale](double value, int decimals) {
    // Without "-0.00".
    const double scale = std::pow(10, decimals);
    return locale.toString(std::round(value * scale) / scale + 0.0, 'f', decimals);
  };
  const auto length = [&number](double millimeters) {
    const UserSettings& user = UserSettings::Instance();
    return number(millimeters / user.unitMillimeters(), user.unitDecimals());
  };
  const Vec3d& movement = moved.movement();
  switch (tool_) {
    case ArrangeTool::kMove:
      SetDragText((moved.handle() == Handle::kPlate
                       ? tr("%1, %2 %3").arg(length(movement.x), length(movement.y))
                       : tr("%1 %2").arg(length(movement.x + movement.y + movement.z)))
                      .arg(UserSettings::Instance().unitName()));
      break;
    case ArrangeTool::kRotate:
      SetDragText(tr("%1°").arg(number(moved.angle(), 1)));
      break;
    case ArrangeTool::kScale:
      SetDragText(tr("%1%").arg(number(moved.factor() * 100, 1)));
      break;
  }
  update();
}

void Viewport::MovePlane(const HandleDrag& moved) {
  if (handle_drag_ && moved.Change(false) != handle_drag_->Change(false)) {
    handle_drag_ = moved;
    solid_tool_->SetPlaneFrame(drag_plane_ * moved.Change(false));
  }
}

void Viewport::FinishHandleDrag() {
  if (!handle_drag_) {
    return;
  }
  if (HasPlane()) {
    handle_drag_.reset();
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
    if (HasPlane()) {
      solid_tool_->SetPlaneFrame(drag_plane_);
    }
    preview_.reset();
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
  const std::array<std::pair<std::string_view, std::function<void()>>, 19> simple = {
      {{action::kSettle, [this] { document_->settleSelection(); }},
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
  const auto insert = std::ranges::find(kInserts, action);
  const auto mirror = std::ranges::find(kMirrors, action);
  if (!is_nudge && mirror == kMirrors.end() && insert == kInserts.end() && found == simple.end()) {
    return false;
  }
  if (!document_) {
    return true;
  }
  if (is_nudge) {
    Nudge(nudge->right, nudge->back, nudge->up, action == nudge->small_action);
  } else if (mirror != kMirrors.end()) {
    document_->mirrorSelection(static_cast<int>(mirror - kMirrors.begin()));
  } else if (insert != kInserts.end()) {
    document_->AddPrimitive(static_cast<PrimitiveShape>(insert - kInserts.begin()),
                            MiddleOnPlate());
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
    if (picking == Picking::kNone) {
      unsetCursor();
    } else {
      setCursor(Qt::CrossCursor);
    }
    update();
    emit pickingChanged();
  }
}

void Viewport::PickAt(const QPointF& position) {
  const Ray ray = RayAt(position);
  const std::optional<PickHit> hit =
      Pick(*document_->scene(), ray, document_->Hidden(*document_->scene()));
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
  }
}

void Viewport::Click(const Press& press) {
  // A second click that means nothing special is like any other.
  auto action = press.is_double_click
                    ? Controls::ActionForDoubleClick(press.button, press.held_keys)
                    : std::nullopt;
  if (!action) {
    action = Controls::ActionForClick(press.button, press.held_keys);
  }
  if (document_ && picking_ != Picking::kNone && Controls::IsHandleButton(press.button)) {
    PickAt(press.start);
    return;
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
  const std::optional<PickHit> hit =
      Pick(*document_->scene(), RayAt(press.start), document_->Hidden(*document_->scene()));
  if (*action == action::kSelect) {
    document_->SetSelection(hit ? Selection{hit->instance} : Selection{});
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
  const auto action = Controls::ActionForScrolling(kind, event->modifiers());
  if (press_ || !action) {
    event->ignore();
    return;
  }
  // One notch of a usual wheel is 120.
  const double notches = event->angleDelta().y() / 120.0;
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
    if (const auto hit = Pick(*document_->scene(), ray, document_->Hidden(*document_->scene()))) {
      return hit->point;
    }
  }
  return camera_.AtTargetDepth(ray);
}

Vec3d Viewport::MiddleOnPlate() const { return OnPlateHeight(0.5, 0.5); }

Vec3d Viewport::OnPlateHeight(double x, double y) const {
  const Ray ray = camera_.RayThrough(x, y, AspectRatio());
  const double distance = ray.direction.z != 0 ? -ray.origin.z / ray.direction.z : -1;
  return distance > 0 ? ray.origin + ray.direction * distance : camera_.target;
}

QPointF Viewport::spotAt(const QPointF& position) const {
  Vec3d spot = MiddleOnPlate();
  if (document_ && contains(position) && width() > 0 && height() > 0) {
    const Scene& scene = *document_->scene();
    const Vec3d point = OnPlateHeight(position.x() / width(), position.y() / height());
    const Vec3d from_corner = point - scene.PlateOrigin(NearestPlate(scene, point));
    if (from_corner.x >= 0 && from_corner.x <= scene.plate_width_mm && from_corner.y >= 0 &&
        from_corner.y <= scene.plate_depth_mm) {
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
    if (const auto selected = document_->scene()->WorldBounds(document_->selection())) {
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
  update();
  emit azimuthChanged();
  emit cameraChanged();
}

ViewportFrame Viewport::frame() const {
  ViewportFrame result;
  result.scene = document_ ? document_->scene() : std::make_shared<const Scene>();
  if (preview_) {
    result.scene = preview_;
  }
  result.handles = Handles();
  result.active_handle = hovered_;
  result.x_axis_color = x_axis_color_;
  result.y_axis_color = y_axis_color_;
  result.z_axis_color = z_axis_color_;
  result.active_handle_color = active_handle_color_;
  result.camera = camera_;
  result.background_color = background_color_;
  result.grid_color = grid_color_;
  result.object_color = object_color_;
  result.selection_color = selection_color_;
  result.edge_color = edge_color_;
  result.style = UserSettings::Instance().settings().view_style;
  result.hole_color = hole_color_;
  result.crowded_edge_color = crowded_edge_color_;
  result.crossing_color = crossing_color_;
  if (document_) {
    result.selection = document_->selection();
    result.reports = show_faults_ ? document_->reports() : nullptr;
  }
  if (window() != nullptr) {
    result.pixels_per_point = static_cast<float>(window()->effectiveDevicePixelRatio());
  }
  if (IsCombining()) {
    AddCombining(result);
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
