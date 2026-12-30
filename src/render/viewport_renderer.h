#ifndef MULCIBER_RENDER_VIEWPORT_RENDERER_H_
#define MULCIBER_RENDER_VIEWPORT_RENDERER_H_

#include <QColor>
#include <QQuickRhiItem>
#include <QQuickWindow>
#include <QString>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/nearest.h"
#include "core/view/camera.h"
#include "core/view/ground.h"
#include "core/view/handles.h"
#include "core/view/paint_layer.h"
#include "core/view/plate_lines.h"
#include "core/view/smooth_normals.h"
#include "core/view/tilted_plane.h"
#include "core/view/view_style.h"

namespace mulciber {

// The results of checking meshes. A mesh that isn't in it wasn't checked yet.
// Null for those that aren't known yet.
using MeshNormals = std::map<MeshPtr, SmoothNormalsPtr>;
using MeshReports = std::map<MeshPtr, std::shared_ptr<const MeshReport>>;

// A box with thin lines, like the one around what is selected.
struct FrameBox {
  Bounds bounds;
  QColor color;
};

// Lines in one color, on top of everything.
struct Outline {
  std::vector<std::array<Vec3d, 2>> lines;
  QColor color;
  std::vector<Vec3d> markers = {};  // Small diamonds.
};

// Areas in one color, on top of surfaces. Shared, since they can be large.
struct Highlight {
  std::shared_ptr<const std::vector<Facet>> facets;  // Never null.
  QColor color;
  // Marks what is selected: a light tint, lines along the triangles, and a border with a rim, so
  // that it doesn't look like a color of the surface. They aren't seen through what is in front of
  // them.
  std::shared_ptr<const std::vector<std::array<Vec3d, 2>>> border = nullptr;
  std::shared_ptr<const std::vector<Vec3d>> points = nullptr;  // The same, as small squares.
};

// An endless grid, on the ground or on a work plane.
struct GroundFrame {
  Matrix4 frame;  // From the grid to the world. Its axes have length 1.
  bool replaces_plates = true;
  bool shows_grid = true;
  bool shows_front_grid = false;
  bool shows_side_grid = false;
  bool shows_axes = true;
  double step_mm = 1;  // Between lines. Farther away or out, every tenth is left, and so on.
  bool has_smaller_steps = true;  // Nearby, a tenth of it, and so on.
};

// How objects look while they are being split.
struct SplitLook {
  Cut plane;  // The normal is the arrow.
  Selection objects;
  std::shared_ptr<const std::vector<std::array<Vec3d, 2>>> lines;  // Where the plane meets them.
  QColor line_color;
  double gap_mm = 0;  // Between the two sides, for looking inside.
  bool keeps_above = true;
  bool keeps_below = true;
  bool shows_painting = true;
  std::optional<QColor> inside_color;  // Otherwise that of the part.
};

// The part whose mesh is being edited. Its edges are shown, and everything else is seen through.
struct EditedLook {
  InstanceId copy;
  std::size_t part = 0;
};

// Marks what looks down and needs support.
struct OverhangLook {
  double degrees = 30;   // Flatter faces are marked. 0 is a ceiling, and 90 a wall.
  double ground_mm = 0;  // What lies there isn't marked.
  QColor color;
};

// Everything needed to draw one picture.
struct ViewportFrame {
  ScenePtr scene;  // Never null.
  Camera camera;
  QColor background_color;
  QColor grid_color;
  PlateLook plate_look;
  std::optional<GroundFrame> ground;
  QColor object_color;    // For parts without a color of their own.
  QColor negative_color;  // For parts that are taken away from the others.
  // Not kColors: only what is painted there has colors, and everything else is `unpainted_color`.
  PaintLayer paint_layer = PaintLayer::kColors;
  QColor unpainted_color;
  QColor here_color;
  QColor not_here_color;
  QColor selection_color;
  QColor edge_color;  // Of the triangles, if `style` shows them.
  QColor hole_color;
  QColor crowded_edge_color;
  QColor crossing_color;
  ViewStyle style = ViewStyle::kShaded;
  std::shared_ptr<const MeshNormals> normals;  // For smooth shading. Null if it is flat.
  Selection selection;
  Selection hidden;                            // Not drawn.
  std::shared_ptr<const MeshReports> reports;  // May be null.
  bool shows_faults = false;                   // Those in `reports`.
  // What it takes away isn't drawn, and what it goes through is filled.
  std::optional<Cut> cut;
  std::optional<SplitLook> split;
  std::optional<OverhangLook> overhangs;
  std::optional<EditedLook> edited;
  std::vector<FrameBox> boxes;
  std::vector<Outline> outlines;
  std::vector<Highlight> highlights;
  std::vector<HandleLine> handles;
  QColor x_axis_color;
  QColor y_axis_color;
  QColor z_axis_color;
  QColor active_handle_color;
  std::optional<Handle> active_handle;  // Under the pointer, or being dragged.
  float pixels_per_point = 1;           // On screens with more pixels, lines need more.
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
