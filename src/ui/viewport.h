#ifndef MULCIBER_UI_VIEWPORT_H_
#define MULCIBER_UI_VIEWPORT_H_

#include <QColor>
#include <QPointer>
#include <QQuickRhiItem>
#include <QtQmlIntegration>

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

  ViewportFrame frame() const override;

 signals:
  void documentChanged();
  void azimuthChanged();
  void colorsChanged();

 protected:
  QQuickRhiItemRenderer* createRenderer() override;

 private:
  QPointer<DocumentModel> document_;
  Camera camera_;
  QColor background_color_ = Qt::white;
  QColor grid_color_ = Qt::gray;
  QColor object_color_ = Qt::lightGray;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_VIEWPORT_H_
