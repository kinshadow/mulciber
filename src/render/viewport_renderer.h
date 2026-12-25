#ifndef MULCIBER_RENDER_VIEWPORT_RENDERER_H_
#define MULCIBER_RENDER_VIEWPORT_RENDERER_H_

#include <QColor>
#include <QQuickRhiItem>
#include <QQuickWindow>
#include <QString>
#include <memory>

#include "core/document/document.h"
#include "core/view/camera.h"

namespace mulciber {

// Everything needed to draw one picture.
struct ViewportFrame {
  ScenePtr scene;  // Never null.
  Camera camera;
  QColor background_color;
  QColor grid_color;
  QColor object_color;  // For parts without a color of their own.
};

// Implemented by the item that shows the viewport. Called while the main thread is stopped.
class ViewportFrameSource {
 public:
  virtual ViewportFrame frame() const = 0;

 protected:
  ~ViewportFrameSource() = default;
};

// Draws a frame with whichever graphics API Qt has chosen. The item that it is created for must
// also be a ViewportFrameSource. Lives on Qt Quick's drawing thread.
std::unique_ptr<QQuickRhiItemRenderer> CreateViewportRenderer();

// The name of the graphics card, or an empty string. For reports.
QString GraphicsDeviceName(QQuickWindow& window);

}  // namespace mulciber

#endif  // MULCIBER_RENDER_VIEWPORT_RENDERER_H_
