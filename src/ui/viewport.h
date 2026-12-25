#ifndef MULCIBER_UI_VIEWPORT_H_
#define MULCIBER_UI_VIEWPORT_H_

#include <QColor>
#include <QPointer>
#include <QQuickRhiItem>
#include <QRectF>
#include <QtQmlIntegration>
#include <optional>
#include <string_view>

#include "core/view/camera.h"
#include "document_model.h"
#include "fault_list_model.h"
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
  Q_PROPERTY(QColor selectionColor MEMBER selection_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor edgeColor MEMBER edge_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor holeColor MEMBER hole_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor crowdedEdgeColor MEMBER crowded_edge_color_ NOTIFY colorsChanged)
  Q_PROPERTY(QColor crossingColor MEMBER crossing_color_ NOTIFY colorsChanged)
  Q_PROPERTY(bool showFaults MEMBER show_faults_ NOTIFY showFaultsChanged)
  // The box that is being dragged to select what is in it. Empty if there is none.
  Q_PROPERTY(QRectF selectionBox READ selectionBox NOTIFY selectionBoxChanged)

 public:
  explicit Viewport(QQuickItem* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  // Which side the camera is on, in degrees around the vertical axis.
  double azimuth() const { return camera_.azimuth_degrees; }
  void setAzimuth(double degrees);

  // Moves the camera so that all objects are visible, or the plate if there are none.
  Q_INVOKABLE void zoomToFit();

  // Moves the camera to a row of `faults`, if it is in one place.
  Q_INVOKABLE void zoomToFault(const mulciber::FaultListModel* faults, int row);

  QRectF selectionBox() const { return selection_box_; }

  // Does an action from Controls::viewActions.
  Q_INVOKABLE void trigger(const QString& action);

  ViewportFrame frame() const override;

 signals:
  void documentChanged();
  void azimuthChanged();
  void colorsChanged();
  void showFaultsChanged();
  void selectionBoxChanged();

 protected:
  QQuickRhiItemRenderer* createRenderer() override;
  bool event(QEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseUngrabEvent() override;
  void wheelEvent(QWheelEvent* event) override;

 private:
  // A button that is down. It is a click until the pointer has moved far enough.
  struct Press {
    Qt::MouseButton button = Qt::NoButton;
    Qt::KeyboardModifiers held_keys;
    QPointF start;
    QPointF position;
    std::string_view drag_action;  // Empty if there is none.
    bool is_drag = false;
  };

  double AspectRatio() const;
  // The point of the model at this place in the item, or the one at the depth of the target.
  Vec3d PointAt(const QPointF& position) const;
  // PointAt(), remembered while the pointer stays there, since looking for it takes time.
  Vec3d AnchorAt(const QPointF& position);
  // What an action turns around or moves with. For orbiting, the user chooses (VI10).
  Vec3d AnchorFor(std::string_view action, const QPointF& position);
  void Click(const Press& press);
  void SetSelectionBox(const QRectF& box);
  void FitTo(const Bounds& bounds);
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

  QPointer<DocumentModel> document_;
  Camera camera_;
  std::optional<Press> press_;
  QRectF selection_box_;
  QMetaObject::Connection shown_connection_;
  Vec3d anchor_;
  std::optional<QPointF> anchor_position_;  // Nothing if anchor_ is out of date.
  QColor background_color_ = Qt::white;
  QColor grid_color_ = Qt::gray;
  QColor object_color_ = Qt::lightGray;
  QColor selection_color_ = Qt::blue;
  QColor edge_color_ = Qt::black;
  QColor hole_color_ = Qt::red;
  QColor crowded_edge_color_ = Qt::magenta;
  QColor crossing_color_ = Qt::cyan;
  bool show_faults_ = true;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_VIEWPORT_H_
