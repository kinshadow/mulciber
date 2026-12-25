#include "viewport.h"

#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>

#include "controls.h"
#include "core/view/pick.h"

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

}  // namespace

Viewport::Viewport(QQuickItem* parent) : QQuickRhiItem(parent) {
  camera_.FitTo(Scene().PlateBounds(), 1.5);
  setSampleCount(4);
  setAcceptedMouseButtons(Qt::AllButtons);
  connect(this, &Viewport::colorsChanged, this, &QQuickItem::update);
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
    connect(document_, &DocumentModel::opened, this, &Viewport::zoomToFit);
  }
  update();
  emit documentChanged();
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
  anchor_position_.reset();
  const ScenePtr scene = document_ ? document_->scene() : std::make_shared<const Scene>();
  camera_.FitTo(scene->WorldBounds().value_or(scene->PlateBounds()), AspectRatio());
  CameraChanged();
}

void Viewport::trigger(const QString& action) {
  const std::string id = action.toStdString();
  anchor_position_.reset();
  if (id == action::kZoomToFit) {
    zoomToFit();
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
  const Vec3d anchor = MiddleOfView();
  const double step = height() * kPanStep;
  const double turn = height() * kOrbitStep / kDegreesPerHeight;
  if (id == action::kZoomIn || id == action::kZoomOut) {
    camera_.Zoom(id == action::kZoomIn ? kZoomStep : 1 / kZoomStep, anchor);
    CameraChanged();
  } else if (id == action::kOrbitLeft) {
    Move(action::kOrbit, {-turn, 0}, anchor);
  } else if (id == action::kOrbitRight) {
    Move(action::kOrbit, {turn, 0}, anchor);
  } else if (id == action::kOrbitUp) {
    Move(action::kOrbit, {0, -turn}, anchor);
  } else if (id == action::kOrbitDown) {
    Move(action::kOrbit, {0, turn}, anchor);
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
      camera_.Zoom(std::clamp(1 + gesture.value(), 0.5, 2.0), AnchorAt(gesture.position()));
      CameraChanged();
      return true;
    }
  }
  return QQuickRhiItem::event(event);
}

void Viewport::mousePressEvent(QMouseEvent* event) {
  const auto action = Controls::ActionForDrag(event->button(), event->modifiers());
  // The first button counts until it is released.
  if (drag_ || !action) {
    return;
  }
  anchor_ = AnchorAt(event->position());
  drag_ = {*action, event->button(), event->position()};
}

void Viewport::mouseMoveEvent(QMouseEvent* event) {
  if (drag_) {
    Move(drag_->action, event->position() - drag_->position, anchor_);
    drag_->position = event->position();
  }
}

void Viewport::mouseReleaseEvent(QMouseEvent* event) {
  if (drag_ && event->button() == drag_->button) {
    drag_.reset();
    anchor_position_.reset();
  }
}

void Viewport::mouseUngrabEvent() {
  drag_.reset();
  anchor_position_.reset();
}

void Viewport::wheelEvent(QWheelEvent* event) {
  const auto action = Controls::ActionForWheel(*event);
  if (drag_ || !action) {
    event->ignore();
    return;
  }
  // One notch of a usual wheel is 120.
  const double notches = event->angleDelta().y() / 120.0;
  if (*action == action::kZoom) {
    camera_.Zoom(std::pow(kZoomStep, std::clamp(notches, -10.0, 10.0)),
                 AnchorAt(event->position()));
    CameraChanged();
  } else {
    Move(*action, Controls::IsTrackpad(*event) ? event->pixelDelta() : event->angleDelta() / 8,
         AnchorAt(event->position()));
  }
}

double Viewport::AspectRatio() const { return width() / std::max(height(), 1.0); }

Vec3d Viewport::PointAt(const QPointF& position) const {
  const Ray ray = camera_.RayThrough(position.x() / std::max(width(), 1.0),
                                     position.y() / std::max(height(), 1.0), AspectRatio());
  if (document_) {
    if (const auto point = Pick(*document_->scene(), ray)) {
      return *point;
    }
  }
  const Vec3d forward = Normalized(camera_.target - ray.origin);
  return ray.origin + ray.direction * (camera_.distance_mm / Dot(ray.direction, forward));
}

Vec3d Viewport::AnchorAt(const QPointF& position) {
  if (anchor_position_ != position) {
    anchor_ = PointAt(position);
    anchor_position_ = position;
  }
  return anchor_;
}

Vec3d Viewport::MiddleOfView() const { return PointAt({width() / 2, height() / 2}); }

void Viewport::Move(std::string_view action, const QPointF& change, const Vec3d& anchor) {
  const double view_height = std::max(height(), 1.0);
  if (action == action::kOrbit) {
    // The model follows the pointer.
    camera_.Orbit(-change.x() / view_height * kDegreesPerHeight,
                  change.y() / view_height * kDegreesPerHeight, anchor);
  } else if (action == action::kPan) {
    camera_.Pan(change.x() / std::max(width(), 1.0), change.y() / view_height, AspectRatio(),
                anchor);
    // The anchor moved, so it is no longer under a pointer that stayed.
    anchor_position_.reset();
  } else if (action == action::kZoom) {
    camera_.Zoom(std::pow(2.0, -change.y() / view_height * 4), anchor);
  }
  CameraChanged();
}

void Viewport::CameraChanged() {
  update();
  emit azimuthChanged();
}

ViewportFrame Viewport::frame() const {
  return {document_ ? document_->scene() : std::make_shared<const Scene>(), camera_,
          background_color_, grid_color_, object_color_};
}

QQuickRhiItemRenderer* Viewport::createRenderer() {
  // Qt takes ownership.
  return CreateViewportRenderer().release();
}

}  // namespace mulciber
