#ifndef MULCIBER_UI_VIEWPORT_H_
#define MULCIBER_UI_VIEWPORT_H_

#include <QColor>
#include <QPointer>
#include <QQuickRhiItem>
#include <QtQmlIntegration>
#include <optional>
#include <string_view>

#include "core/view/camera.h"
#include "document_model.h"
#include "render/viewport_renderer.h"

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
  Q_PROPERTY(double azimuth READ azimuth WRITE setAzimuth NOTIFY azimuthChanged)
  Q_PROPERTY(QColor backgroundColor MEMBER background_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor gridColor MEMBER grid_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor objectColor MEMBER object_color_ NOTIFY colorsChanged)

 public:
  explicit Viewport(QQuickItem* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  // Which side the camera is on, in degrees around the vertical axis.
  double azimuth() const { return camera_.azimuth_degrees; }
  void setAzimuth(double degrees);

  // Moves the camera so that all objects are visible, or the plate if there are none.
  Q_INVOKABLE void zoomToFit();

  // Does an action from Controls::viewActions.
  Q_INVOKABLE void trigger(const QString& action);

  ViewportFrame frame() const override;

 signals:
  void documentChanged();
  void azimuthChanged();
  void colorsChanged();

 protected:
  QQuickRhiItemRenderer* createRenderer() override;
  bool event(QEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseUngrabEvent() override;
  void wheelEvent(QWheelEvent* event) override;

 private:
  struct Drag {
    std::string_view action;
    Qt::MouseButton button;
    QPointF position;
  };

  double AspectRatio() const;
  // The point of the model at this place in the item, or the one at the depth of the target.
  Vec3d PointAt(const QPointF& position) const;
  // PointAt(), remembered while the pointer stays there, since looking for it takes time.
  Vec3d AnchorAt(const QPointF& position);
  // What the camera turns around when no pointer is used.
  Vec3d MiddleOfView() const;
  void Move(std::string_view action, const QPointF& change, const Vec3d& anchor);
  void CameraChanged();

  QPointer<DocumentModel> document_;
  Camera camera_;
  std::optional<Drag> drag_;
  Vec3d anchor_;
  std::optional<QPointF> anchor_position_;  // Nothing if anchor_ is out of date.
  QColor background_color_ = Qt::white;
  QColor grid_color_ = Qt::gray;
  QColor object_color_ = Qt::lightGray;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_VIEWPORT_H_
