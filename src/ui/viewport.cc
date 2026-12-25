#include "viewport.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QQuickWindow>
#include <QStyleHints>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

#include "controls.h"
#include "core/view/pick.h"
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

const ControlSettings& ControlOptions() { return UserSettings::Instance().settings().controls; }

// Turns zooming in into zooming out, and back.
double Reversed(bool reversed, double factor) { return reversed ? 1 / factor : factor; }

}  // namespace

Viewport::Viewport(QQuickItem* parent) : QQuickRhiItem(parent) {
  camera_.FitTo(Scene().PlateBounds(), 1.5);
  setSampleCount(4);
  setAcceptedMouseButtons(Qt::AllButtons);
  connect(this, &Viewport::colorsChanged, this, &QQuickItem::update);
  connect(this, &Viewport::showFaultsChanged, this, &QQuickItem::update);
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
      update();
    });
    connect(document_, &DocumentModel::selectionChanged, this, &QQuickItem::update);
    connect(document_, &DocumentModel::meshesChecked, this, &QQuickItem::update);
    connect(document_, &DocumentModel::opened, this, [this] {
      zoomToFit();
      LogWhenShown();
    });
  }
  update();
  emit documentChanged();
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
  FitTo(scene->WorldBounds().value_or(scene->PlateBounds()));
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
  const std::string id = action.toStdString();
  anchor_position_.reset();
  if (id == action::kZoomToFit) {
    zoomToFit();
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
    document_->clearSelection();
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
  const Vec3d orbit_anchor = AnchorFor(action::kOrbit, {width() / 2, height() / 2});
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
    Move(action::kPan, {-step, 0}, anchor);
  } else if (id == action::kPanRight) {
    Move(action::kPan, {step, 0}, anchor);
  } else if (id == action::kPanUp) {
    Move(action::kPan, {0, -step}, anchor);
  } else if (id == action::kPanDown) {
    Move(action::kPan, {0, step}, anchor);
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
  press_ = {
      .button = event->button(),
      .held_keys = event->modifiers(),
      .start = event->position(),
      .position = event->position(),
      .drag_action = Controls::ActionForDrag(event->button(), event->modifiers()).value_or("")};
}

void Viewport::mouseMoveEvent(QMouseEvent* event) {
  if (!press_ || press_->drag_action.empty()) {
    return;
  }
  if (!press_->is_drag) {
    const QPointF moved = event->position() - press_->start;
    if (moved.manhattanLength() < QGuiApplication::styleHints()->startDragDistance()) {
      return;
    }
    press_->is_drag = true;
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
  } else if (press.drag_action == action::kSelectBox && document_) {
    const double w = std::max(width(), 1.0);
    const double h = std::max(height(), 1.0);
    document_->SetSelection(FindInside(*document_->scene(), camera_, AspectRatio(),
                                       {.left = selection_box_.left() / w,
                                        .top = selection_box_.top() / h,
                                        .right = selection_box_.right() / w,
                                        .bottom = selection_box_.bottom() / h}));
  }
  SetSelectionBox({});
  anchor_position_.reset();
}

void Viewport::mouseUngrabEvent() {
  press_.reset();
  SetSelectionBox({});
  anchor_position_.reset();
}

void Viewport::Click(const Press& press) {
  const auto action = Controls::ActionForClick(press.button, press.held_keys);
  if (!document_ || !action) {
    return;
  }
  const std::optional<PickHit> hit = Pick(*document_->scene(), RayAt(press.start));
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
  const auto action = Controls::ActionForWheel(*event);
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
    MoveByPointer(*action,
                  Controls::IsTrackpad(*event) ? event->pixelDelta() : event->angleDelta() / 8,
                  AnchorFor(*action, event->position()));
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
    if (const auto hit = Pick(*document_->scene(), ray)) {
      return hit->point;
    }
  }
  return camera_.AtTargetDepth(ray);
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
}

ViewportFrame Viewport::frame() const {
  ViewportFrame result;
  result.scene = document_ ? document_->scene() : std::make_shared<const Scene>();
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
  return result;
}

QQuickRhiItemRenderer* Viewport::createRenderer() {
  // Qt takes ownership.
  return CreateViewportRenderer().release();
}

}  // namespace mulciber
