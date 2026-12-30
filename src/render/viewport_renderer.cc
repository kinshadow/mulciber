#include "render/viewport_renderer.h"

#include <rhi/qrhi.h>

#include <QFile>
#include <QMatrix4x4>
#include <QSize>
#include <QSizeF>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "core/document/overhang.h"
#include "core/document/printed_surface.h"
#include "core/geometry/mesh_edges.h"
#include "core/view/colored_surface.h"
#include "core/view/smooth_normals.h"

namespace mulciber {
namespace {

// Matches the block in the shaders, which has std140 layout.
struct Uniforms {
  std::array<float, 16> clip_from_model;
  std::array<float, 16> view_from_model;
  std::array<float, 4> color;
  // Width and height in points, 1 for an orthographic view, and the pixels in a point.
  std::array<float, 4> view;
  // For a point p in the view, the height above the cut is dot(cut, p).
  std::array<float, 4> cut;
  // The first is a number from Pattern. The second is 1 or -1 if overhangs are marked: whether
  // triangles that look to the front are seen from outside. The third is how thick lines are.
  std::array<float, 4> pattern;
  std::array<float, 4> up;        // Like `cut`, for the height above the ground.
  std::array<float, 4> overhang;  // A color, and the cosine of the angle to the ground.
};
static_assert(sizeof(Uniforms) == 224);

// Matches mesh.frag and colored.frag.
enum class Pattern { kNone, kStripes, kDots, kSelected };

// A corner of a strip with a fixed width on the screen, whatever the distance.
struct OverlayVertex {
  Vec3f position;
  Vec3f toward;                 // The other end of the line, or the same position.
  std::array<float, 2> offset;  // In points, along the line and across it.
};
static_assert(sizeof(OverlayVertex) == 32);

struct GpuOverlay {
  std::unique_ptr<QRhiBuffer> vertices;
  quint32 vertex_count = 0;
};

struct GpuMesh {
  std::unique_ptr<QRhiBuffer> vertices;
  std::unique_ptr<QRhiBuffer> indices;
  quint32 index_count = 0;
};

// Pairs of vertices of a GpuMesh.
struct GpuEdges {
  std::unique_ptr<QRhiBuffer> indices;
  quint32 index_count = 0;
};

QShader LoadShader(const QString& name) {
  QFile file(QStringLiteral(":/shaders/") + name);
  return file.open(QIODevice::ReadOnly) ? QShader::fromSerialized(file.readAll()) : QShader();
}

QMatrix4x4 ToQt(const Matrix4& matrix) {
  QMatrix4x4 result(Qt::Uninitialized);
  for (std::size_t column = 0; column < 4; ++column) {
    for (std::size_t row = 0; row < 4; ++row) {
      result(static_cast<int>(row), static_cast<int>(column)) =
          static_cast<float>(matrix.at(row, column));
    }
  }
  return result;
}

// What to add to the depth of a place so that it is nearer by the size of a few points there. In a
// perspective view that is the same number for all distances.
float NearerInClip(const QMatrix4x4& clip_from_view, const std::array<float, 4>& view_info) {
  constexpr float kPoints = 4;
  const float per_point = 2 / (std::abs(clip_from_view(1, 1)) * std::max(view_info[1], 1.0F));
  const bool is_orthographic = view_info[2] > 0;
  return kPoints * per_point * clip_from_view(2, is_orthographic ? 2 : 3);
}

// `shared` has what is the same for everything.
Uniforms MakeUniforms(const Uniforms& shared, const QMatrix4x4& clip_from_view,
                      const Matrix4& view_from_model, const QColor& color,
                      const std::array<float, 4>& view_info, const std::array<float, 4>& cut,
                      Pattern pattern, float outside, float thickness) {
  Uniforms result = shared;
  const QMatrix4x4 view = ToQt(view_from_model);
  std::ranges::copy(std::span(view.constData(), 16), result.view_from_model.begin());
  const QMatrix4x4 clip = clip_from_view * view;
  std::ranges::copy(std::span(clip.constData(), 16), result.clip_from_model.begin());
  result.color = {color.redF(), color.greenF(), color.blueF(), color.alphaF()};
  result.view = view_info;
  result.cut = cut;
  result.pattern = {static_cast<float>(pattern), outside, thickness,
                    NearerInClip(clip_from_view, view_info)};
  return result;
}

// Two triangles.
void AddStrip(std::vector<OverlayVertex>& vertices, const std::array<OverlayVertex, 4>& corners) {
  for (const std::size_t corner : {0U, 1U, 2U, 2U, 1U, 3U}) {
    vertices.push_back(corners.at(corner));
  }
}

void AddLine(std::vector<OverlayVertex>& vertices, const Vec3f& a, const Vec3f& b) {
  constexpr float kHalfWidth = 1.5F;
  // Seen from its other end, a line runs the other way, which swaps its sides.
  AddStrip(vertices, {{{a, b, {-kHalfWidth, kHalfWidth}},
                       {a, b, {-kHalfWidth, -kHalfWidth}},
                       {b, a, {-kHalfWidth, -kHalfWidth}},
                       {b, a, {-kHalfWidth, kHalfWidth}}}});
}

// The outline of a diamond, which can be found even if what it marks is smaller than a pixel.
void AddMarker(std::vector<OverlayVertex>& vertices, const Vec3f& position) {
  constexpr float kOuter = 11;
  constexpr float kInner = 8;
  constexpr std::array<std::array<float, 2>, 4> kDirections = {{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
  for (std::size_t i = 0; i < 4; ++i) {
    const std::array<float, 2>& from = kDirections.at(i);
    const std::array<float, 2>& to = kDirections.at((i + 1) % 4);
    AddStrip(vertices, {{{position, position, {from[0] * kOuter, from[1] * kOuter}},
                         {position, position, {from[0] * kInner, from[1] * kInner}},
                         {position, position, {to[0] * kOuter, to[1] * kOuter}},
                         {position, position, {to[0] * kInner, to[1] * kInner}}}});
  }
}

// A small square.
void AddPoint(std::vector<OverlayVertex>& vertices, const Vec3f& position) {
  constexpr float kHalf = 3.5F;
  AddStrip(vertices, {{{position, position, {-kHalf, -kHalf}},
                       {position, position, {kHalf, -kHalf}},
                       {position, position, {-kHalf, kHalf}},
                       {position, position, {kHalf, kHalf}}}});
}

// Limits for meshes that are nothing but holes. The longest come first.
constexpr std::size_t kMaxOverlayLines = 200'000;
constexpr std::size_t kMaxMarkers = 5'000;
// In triangles. With more, the edges would only be a gray surface, and slow.
constexpr std::size_t kMostEditedEdges = 1'000'000;

std::vector<OverlayVertex> HoleOverlay(const MeshReport& report) {
  std::vector<OverlayVertex> vertices;
  std::size_t lines = 0;
  std::size_t markers = 0;
  for (const MeshReport::Hole& hole : report.holes) {
    const std::vector<Vec3f>& outline = hole.outline;
    Vec3d sum;
    for (const Vec3f& point : outline) {
      sum = sum + ToDouble(point);
    }
    if (markers++ < kMaxMarkers) {
      AddMarker(vertices, ToFloat(sum * (1.0 / static_cast<double>(outline.size()))));
    }
    if (lines + outline.size() > kMaxOverlayLines) {
      continue;
    }
    lines += outline.size();
    for (std::size_t i = 1; i < outline.size(); ++i) {
      AddLine(vertices, outline[i - 1], outline[i]);
    }
    if (hole.is_loop) {
      AddLine(vertices, outline.back(), outline.front());
    }
  }
  return vertices;
}

std::vector<OverlayVertex> LineOverlay(std::span<const std::array<Vec3f, 2>> lines) {
  std::vector<OverlayVertex> vertices;
  for (const auto& [a, b] : lines.first(std::min(lines.size(), kMaxOverlayLines))) {
    AddLine(vertices, a, b);
  }
  return vertices;
}

// The edges of a box with corners at 0 and 1, as pairs of points.
std::vector<Vec3f> MakeBoxEdges() {
  std::vector<Vec3f> points;
  for (const float a : {0.0F, 1.0F}) {
    for (const float b : {0.0F, 1.0F}) {
      for (const float end : {0.0F, 1.0F}) {
        points.push_back({end, a, b});
      }
      for (const float end : {0.0F, 1.0F}) {
        points.push_back({a, end, b});
      }
      for (const float end : {0.0F, 1.0F}) {
        points.push_back({a, b, end});
      }
    }
  }
  return points;
}

Color ToColor(const QColor& color) {
  return {static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
          static_cast<std::uint8_t>(color.blue()), 255};
}

// What a colored surface was made from. When any of it changes, it is made again.
// A mesh and what makes it look smooth, or null if it is flat.
using MeshKey = std::pair<MeshPtr, SmoothNormalsPtr>;

struct ColoredKey {
  MeshPtr mesh;
  SurfaceColorsPtr colors;  // For PaintLayer::kColors. Otherwise `data` has them.
  PartFileDataPtr data;
  PaintLayer layer = PaintLayer::kColors;
  QRgb base = 0;
  SmoothNormalsPtr normals;  // Null if it is flat.

  friend auto operator<=>(const ColoredKey&, const ColoredKey&) = default;
};

struct Overlay {
  GpuOverlay holes;
  GpuOverlay crowded_edges;
  GpuOverlay crossings;
};

// Nothing is above it.
constexpr std::array<float, 4> kNoCut = {0, 0, 0, -1};

// The plane of `cut` for points in the view.
std::array<float, 4> CutInView(const Cut& cut, const Matrix4& view) {
  const Vec3d normal = view.TransformVector(cut.normal);
  return {static_cast<float>(normal.x), static_cast<float>(normal.y), static_cast<float>(normal.z),
          static_cast<float>(-Dot(normal, view.TransformPoint(cut.point)))};
}

// The parts of the uniforms that mark overhangs.
Uniforms OverhangUniforms(const std::optional<OverhangLook>& look, const Matrix4& view) {
  Uniforms result{};
  if (look) {
    // Rounding would leave spots on faces with just this angle.
    constexpr double kMarginDegrees = 0.25;
    const double degrees = std::max(look->degrees - kMarginDegrees, 0.0);
    result.up = CutInView({{0, 0, look->ground_mm + kLyingMm}, {0, 0, 1}}, view);
    result.overhang = {look->color.redF(), look->color.greenF(), look->color.blueF(),
                       static_cast<float>(std::cos(degrees * std::numbers::pi / 180))};
  }
  return result;
}

double Determinant(const Matrix4& m) {
  const auto column = [&m](std::size_t i) { return Vec3d{m.at(0, i), m.at(1, i), m.at(2, i)}; };
  return Dot(column(0), Cross(column(1), column(2)));
}

// One set of uniforms, and what to draw with it. A null pointer means to draw nothing.
struct MeshItem {
  const GpuMesh* mesh = nullptr;
  quint32 slot = 0;
};
struct SeeThroughItem {
  MeshItem item;
  bool is_colored = false;
  double depth = 0;  // Of the middle, toward the camera.
};
// Where the cut goes through a solid.
struct CapItem {
  MeshItem solid;
  quint32 slot = 0;  // For a rectangle that covers it.
};
struct EdgeItem {
  const GpuMesh* mesh = nullptr;  // Has the vertices.
  const GpuEdges* edges = nullptr;
  quint32 slot = 0;
};
struct HandleOverlay {
  Handle handle = Handle::kX;
  GpuOverlay lines;
};
struct OverlayItem {
  const GpuOverlay* overlay = nullptr;
  quint32 slot = 0;
  bool is_hidden_behind = false;  // By what is in front of it. Otherwise it is on top.
};
// What is drawn of an object. There are two for one that is being split.
struct Piece {
  Matrix4 shift;
  std::optional<Cut> cut;
  Pattern pattern = Pattern::kNone;
  bool is_removed = false;
  const SplitLook* split = nullptr;  // If it is a side of one.
};

class ViewportRenderer : public QQuickRhiItemRenderer {
 protected:
  void initialize(QRhiCommandBuffer* /*commands*/) override {
    // Also called after a resize. A new QRhi means that the graphics device was lost, and
    // everything on it with it.
    if (rhi_ == rhi() && sample_count_ == renderTarget()->sampleCount()) {
      return;
    }
    rhi_ = rhi();
    sample_count_ = renderTarget()->sampleCount();
    meshes_.clear();
    colored_.clear();
    edges_.clear();
    overlays_.clear();
    handle_overlays_.clear();
    split_lines_ = {};
    highlights_.clear();
    borders_.clear();
    points_.clear();
    split_lines_source_.reset();
    grid_.reset();
    box_.reset();
    square_.reset();
    line_pipeline_.reset();
    mesh_pipeline_.reset();
    colored_pipeline_.reset();
    see_through_pipeline_.reset();
    colored_see_through_pipeline_.reset();
    overlay_pipeline_.reset();
    surface_line_pipeline_.reset();
    ground_pipeline_.reset();
    counting_pipeline_.reset();
    cap_pipeline_.reset();
    see_through_cap_pipeline_.reset();
    bindings_.reset();
    uniforms_.reset();
    uniform_capacity_ = 0;
    uniform_stride_ = static_cast<quint32>(rhi_->ubufAligned(sizeof(Uniforms)));
    ReserveUniforms(16);
    const QRhiVertexInputLayout plain =
        Layout(sizeof(Vec3f), {{0, 0, QRhiVertexInputAttribute::Float3, 0}});
    const QRhiVertexInputLayout colored =
        Layout(sizeof(ColoredVertex),
               {{0, 0, QRhiVertexInputAttribute::Float3, offsetof(ColoredVertex, position)},
                {0, 1, QRhiVertexInputAttribute::UNormByte4, offsetof(ColoredVertex, color)},
                {0, 2, QRhiVertexInputAttribute::UNormByte4, offsetof(ColoredVertex, normal)}});
    const QRhiVertexInputLayout shaded =
        Layout(sizeof(ShadedVertex),
               {{0, 0, QRhiVertexInputAttribute::Float3, offsetof(ShadedVertex, position)},
                {0, 2, QRhiVertexInputAttribute::UNormByte4, offsetof(ShadedVertex, normal)}});
    // Only where they are, for lines.
    const QRhiVertexInputLayout places =
        Layout(sizeof(ShadedVertex),
               {{0, 0, QRhiVertexInputAttribute::Float3, offsetof(ShadedVertex, position)}});
    const QRhiVertexInputLayout overlay =
        Layout(sizeof(OverlayVertex),
               {{0, 0, QRhiVertexInputAttribute::Float3, offsetof(OverlayVertex, position)},
                {0, 1, QRhiVertexInputAttribute::Float3, offsetof(OverlayVertex, toward)},
                {0, 2, QRhiVertexInputAttribute::Float2, offsetof(OverlayVertex, offset)}});
    mesh_pipeline_ = CreatePipeline(QStringLiteral("mesh"), shaded, Depth::kTestAndWrite);
    colored_pipeline_ = CreatePipeline(QStringLiteral("colored"), colored, Depth::kTestAndWrite);
    // Doesn't hide what is behind it, not even in the depth buffer.
    see_through_pipeline_ = CreatePipeline(QStringLiteral("mesh"), shaded, Depth::kTest);
    colored_see_through_pipeline_ =
        CreatePipeline(QStringLiteral("colored"), colored, Depth::kTest);
    // Seen through everything.
    overlay_pipeline_ = CreatePipeline(QStringLiteral("overlay"), overlay, Depth::kIgnore);
    surface_line_pipeline_ = CreatePipeline(QStringLiteral("overlay"), overlay, Depth::kTest);
    ground_pipeline_ = CreatePipeline(QStringLiteral("ground"), plain, Depth::kTest);
    line_pipeline_ = CreatePipeline(QStringLiteral("line"), plain, Depth::kTestAndWrite,
                                    QRhiGraphicsPipeline::Lines);
    edge_pipeline_ = CreatePipeline(QStringLiteral("line"), places, Depth::kTestAndWrite,
                                    QRhiGraphicsPipeline::Lines);
    counting_pipeline_ = CreatePipeline(QStringLiteral("line"), places, Depth::kIgnore,
                                        QRhiGraphicsPipeline::Triangles, Stencil::kCount);
    cap_pipeline_ = CreatePipeline(QStringLiteral("cap"), plain, Depth::kTestAndWrite,
                                   QRhiGraphicsPipeline::Triangles, Stencil::kFill);
    see_through_cap_pipeline_ = CreatePipeline(QStringLiteral("cap"), plain, Depth::kTest,
                                               QRhiGraphicsPipeline::Triangles, Stencil::kFill);
  }

  void synchronize(QQuickRhiItem* item) override {
    if (const auto* source = dynamic_cast<const ViewportFrameSource*>(item)) {
      frame_ = source->frame();
    }
  }

  void render(QRhiCommandBuffer* commands) override {
    QRhiResourceUpdateBatch* updates = rhi_->nextResourceUpdateBatch();
    const bool ready = frame_.scene != nullptr && mesh_pipeline_ && colored_pipeline_ &&
                       see_through_pipeline_ && colored_see_through_pipeline_ &&
                       overlay_pipeline_ && surface_line_pipeline_ && ground_pipeline_ &&
                       line_pipeline_ && edge_pipeline_ && counting_pipeline_ && cap_pipeline_ &&
                       see_through_cap_pipeline_;
    if (ready) {
      UpdateLines(*updates);
      UpdateMeshes(*updates);
      UpdateOverlays(*updates);
      UpdateHandles(*updates);
      UpdateItems(*updates);
    }

    const QSize size = renderTarget()->pixelSize();
    commands->beginPass(renderTarget(), frame_.background_color, {1.0F, 0}, updates);
    if (ready) {
      viewport_ = {0, 0, static_cast<float>(size.width()), static_cast<float>(size.height())};
      UsePipeline(*commands, *line_pipeline_);
      DrawLines(*commands, *grid_, grid_points_, grid_slots_);
      DrawMeshes(*commands, *mesh_pipeline_, plain_items_);
      DrawMeshes(*commands, *colored_pipeline_, colored_items_);
      const bool is_xray = frame_.style == ViewStyle::kXray;
      if (!is_xray) {
        DrawCaps(*commands, *cap_pipeline_);
      }
      UsePipeline(*commands, *ground_pipeline_);
      DrawLines(*commands, *square_, kSquarePoints, ground_slots_);
      DrawSeeThrough(*commands);
      if (is_xray) {
        DrawCaps(*commands, *see_through_cap_pipeline_);
      }
      UsePipeline(*commands, *edge_pipeline_);
      DrawEdges(*commands);
      UsePipeline(*commands, *line_pipeline_);
      DrawLines(*commands, *box_, kBoxPoints, box_slots_);
      for (const OverlayItem& item : overlay_items_) {
        UsePipeline(*commands,
                    item.is_hidden_behind ? *surface_line_pipeline_ : *overlay_pipeline_);
        BindUniforms(*commands, item.slot);
        const QRhiCommandBuffer::VertexInput vertices(item.overlay->vertices.get(), 0);
        commands->setVertexInput(0, 1, &vertices);
        commands->draw(item.overlay->vertex_count);
      }
    }
    commands->endPass();
  }

 private:
  enum class Depth { kTestAndWrite, kTest, kIgnore };
  // For filling what is cut: the first draws nothing, but counts how many surfaces are entered and
  // left behind each pixel. The second draws where these aren't as many, which is where the cut is
  // inside, and clears the count.
  enum class Stencil { kIgnore, kCount, kFill };

  static constexpr quint32 kBoxPoints = 24;
  static constexpr quint32 kSquarePoints = 6;

  void UsePipeline(QRhiCommandBuffer& commands, QRhiGraphicsPipeline& pipeline) {
    commands.setGraphicsPipeline(&pipeline);
    commands.setViewport(viewport_);
  }

  void DrawLines(QRhiCommandBuffer& commands, QRhiBuffer& points, quint32 point_count,
                 const std::vector<quint32>& slots_to_draw) {
    const QRhiCommandBuffer::VertexInput vertices(&points, 0);
    commands.setVertexInput(0, 1, &vertices);
    for (const quint32 slot : slots_to_draw) {
      BindUniforms(commands, slot);
      commands.draw(point_count);
    }
  }

  void DrawMeshes(QRhiCommandBuffer& commands, QRhiGraphicsPipeline& pipeline,
                  const std::vector<MeshItem>& items) {
    UsePipeline(commands, pipeline);
    for (const MeshItem& item : items) {
      DrawMesh(commands, item);
    }
  }

  void DrawSeeThrough(QRhiCommandBuffer& commands) {
    const QRhiGraphicsPipeline* used = nullptr;
    for (const SeeThroughItem& entry : see_through_items_) {
      QRhiGraphicsPipeline& pipeline =
          entry.is_colored ? *colored_see_through_pipeline_ : *see_through_pipeline_;
      if (used != &pipeline) {
        UsePipeline(commands, pipeline);
        used = &pipeline;
      }
      DrawMesh(commands, entry.item);
    }
  }

  void DrawCaps(QRhiCommandBuffer& commands, QRhiGraphicsPipeline& pipeline) {
    for (const CapItem& item : cap_items_) {
      UsePipeline(commands, *counting_pipeline_);
      DrawMesh(commands, item.solid);
      UsePipeline(commands, pipeline);
      commands.setStencilRef(0);
      DrawLines(commands, *square_, kSquarePoints, {item.slot});
    }
  }

  void DrawMesh(QRhiCommandBuffer& commands, const MeshItem& item) {
    if (item.mesh->index_count == 0) {
      return;
    }
    BindUniforms(commands, item.slot);
    const QRhiCommandBuffer::VertexInput vertices(item.mesh->vertices.get(), 0);
    commands.setVertexInput(0, 1, &vertices, item.mesh->indices.get(), 0,
                            QRhiCommandBuffer::IndexUInt32);
    commands.drawIndexed(item.mesh->index_count);
  }

  void DrawEdges(QRhiCommandBuffer& commands) {
    for (const EdgeItem& item : edge_items_) {
      if (item.mesh->index_count == 0 || item.edges->index_count == 0) {
        continue;
      }
      BindUniforms(commands, item.slot);
      const QRhiCommandBuffer::VertexInput vertices(item.mesh->vertices.get(), 0);
      commands.setVertexInput(0, 1, &vertices, item.edges->indices.get(), 0,
                              QRhiCommandBuffer::IndexUInt32);
      commands.drawIndexed(item.edges->index_count);
    }
  }

  void BindUniforms(QRhiCommandBuffer& commands, quint32 slot) {
    const QRhiCommandBuffer::DynamicOffset offset(0, slot * uniform_stride_);
    commands.setShaderResources(bindings_.get(), 1, &offset);
  }

  // Makes room for `count` sets of uniforms.
  void ReserveUniforms(quint32 count) {
    if (count <= uniform_capacity_) {
      return;
    }
    uniform_capacity_ = std::max(count, uniform_capacity_ * 2);
    uniforms_.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer,
                                    uniform_capacity_ * uniform_stride_));
    uniforms_->create();
    if (!bindings_) {
      bindings_.reset(rhi_->newShaderResourceBindings());
    }
    bindings_->setBindings({QRhiShaderResourceBinding::uniformBufferWithDynamicOffset(
        0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage,
        uniforms_.get(), sizeof(Uniforms))});
    bindings_->create();
  }

  static QRhiVertexInputLayout Layout(quint32 stride,
                                      std::initializer_list<QRhiVertexInputAttribute> attributes) {
    QRhiVertexInputLayout layout;
    layout.setBindings({{stride}});
    layout.setAttributes(attributes);
    return layout;
  }

  // Null if this graphics API has no matching shader.
  std::unique_ptr<QRhiGraphicsPipeline> CreatePipeline(
      const QString& shader, const QRhiVertexInputLayout& layout, Depth depth,
      QRhiGraphicsPipeline::Topology topology = QRhiGraphicsPipeline::Triangles,
      Stencil stencil = Stencil::kIgnore) {
    std::unique_ptr<QRhiGraphicsPipeline> pipeline(rhi_->newGraphicsPipeline());
    pipeline->setTopology(topology);
    pipeline->setDepthTest(depth != Depth::kIgnore);
    pipeline->setDepthWrite(depth == Depth::kTestAndWrite);
    if (topology == QRhiGraphicsPipeline::Triangles && depth == Depth::kTestAndWrite &&
        stencil == Stencil::kIgnore) {
      // A little farther away than they are, so that the edges on them aren't hidden in places.
      pipeline->setDepthBias(1);
      pipeline->setSlopeScaledDepthBias(1);
    }
    pipeline->setSampleCount(sample_count_);
    QRhiGraphicsPipeline::TargetBlend blend;  // For premultiplied alpha, which is the default.
    blend.enable = true;
    if (stencil != Stencil::kIgnore) {
      SetStencil(*pipeline, stencil);
    }
    if (stencil == Stencil::kCount) {
      blend.colorWrite = {};
    }
    pipeline->setTargetBlends({blend});
    pipeline->setShaderStages(
        {{QRhiShaderStage::Vertex, LoadShader(shader + QStringLiteral(".vert.qsb"))},
         {QRhiShaderStage::Fragment, LoadShader(shader + QStringLiteral(".frag.qsb"))}});
    pipeline->setVertexInputLayout(layout);
    pipeline->setShaderResourceBindings(bindings_.get());
    pipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
    return pipeline->create() ? std::move(pipeline) : nullptr;
  }

  static void SetStencil(QRhiGraphicsPipeline& pipeline, Stencil stencil) {
    using Pipeline = QRhiGraphicsPipeline;
    pipeline.setStencilTest(true);
    pipeline.setFlags(Pipeline::UsesStencilRef);
    if (stencil == Stencil::kCount) {
      pipeline.setStencilFront(
          {Pipeline::Keep, Pipeline::Keep, Pipeline::IncrementAndWrap, Pipeline::Always});
      pipeline.setStencilBack(
          {Pipeline::Keep, Pipeline::Keep, Pipeline::DecrementAndWrap, Pipeline::Always});
    } else {
      const Pipeline::StencilOpState fill = {Pipeline::Keep, Pipeline::StencilZero,
                                             Pipeline::StencilZero, Pipeline::NotEqual};
      pipeline.setStencilFront(fill);
      pipeline.setStencilBack(fill);
    }
  }

  std::unique_ptr<QRhiBuffer> Upload(QRhiResourceUpdateBatch& updates, QRhiBuffer::UsageFlags usage,
                                     std::span<const std::byte> bytes) {
    std::unique_ptr<QRhiBuffer> buffer(
        rhi_->newBuffer(QRhiBuffer::Immutable, usage, static_cast<quint32>(bytes.size())));
    if (!buffer->create()) {
      return nullptr;
    }
    updates.uploadStaticBuffer(buffer.get(), bytes.data());
    return buffer;
  }

  // The grid of a plate, and the box around what is selected.
  void UpdateLines(QRhiResourceUpdateBatch& updates) {
    if (!box_) {
      const std::vector<Vec3f> edges = MakeBoxEdges();
      box_ = Upload(updates, QRhiBuffer::VertexBuffer, std::as_bytes(std::span(edges)));
    }
    if (!square_) {
      constexpr std::array<Vec3f, kSquarePoints> kSquare = {
          {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 0, 0}, {1, 1, 0}, {0, 1, 0}}};
      square_ = Upload(updates, QRhiBuffer::VertexBuffer, std::as_bytes(std::span(kSquare)));
    }
    if (grid_ && grid_bed_ == frame_.scene->bed && grid_look_ == frame_.plate_look) {
      return;
    }
    const std::vector<Vec3f> points = PlateLines(frame_.scene->bed, frame_.plate_look);
    grid_ = Upload(updates, QRhiBuffer::VertexBuffer, std::as_bytes(std::span(points)));
    grid_points_ = grid_ ? static_cast<quint32>(points.size()) : 0;
    grid_bed_ = frame_.scene->bed;
    grid_look_ = frame_.plate_look;
  }

  bool ShowsEdges() const {
    return frame_.style == ViewStyle::kEdges || frame_.style == ViewStyle::kWireframe;
  }
  bool ShowsEdgesOf(const Part& part, bool is_edited) const {
    return ShowsEdges() || (is_edited && part.mesh->triangles().size() <= kMostEditedEdges);
  }
  // Some copy of the part.
  bool IsEdited(const Object& object, const Part& part) const {
    return frame_.edited && frame_.edited->copy.object == object.id &&
           frame_.edited->part == static_cast<std::size_t>(&part - object.parts.data());
  }

  SmoothNormalsPtr NormalsOf(const MeshPtr& mesh) const {
    if (!frame_.normals) {
      return nullptr;
    }
    const auto found = frame_.normals->find(mesh);
    return found != frame_.normals->end() ? found->second : nullptr;
  }

  MeshKey MeshKeyOf(const Part& part) const { return {part.mesh, NormalsOf(part.mesh)}; }

  // The key of the colors of a part, or nothing if it is drawn in one color.
  std::optional<ColoredKey> ColoredKeyOf(const Part& part) const {
    if (part.role != PartRole::kNormal) {
      return std::nullopt;
    }
    if (frame_.paint_layer != PaintLayer::kColors) {
      return part.file_data && part.file_data->attributes && part.file_data->mesh == part.mesh
                 ? std::optional(ColoredKey{part.mesh, nullptr, part.file_data, frame_.paint_layer,
                                            ColorOf(part).rgb(), NormalsOf(part.mesh)})
                 : std::nullopt;
    }
    return part.surface
               ? std::optional(ColoredKey{part.mesh, part.surface, nullptr, PaintLayer::kColors,
                                          ColorOf(part).rgb(), NormalsOf(part.mesh)})
               : std::nullopt;
  }

  QColor ColorOf(const Part& part) const {
    if (part.role == PartRole::kNegative) {
      return frame_.negative_color;
    }
    if (frame_.paint_layer != PaintLayer::kColors) {
      return frame_.unpainted_color;
    }
    const std::optional<Color> color = frame_.scene->PartColor(part);
    return color ? QColor(color->red, color->green, color->blue) : frame_.object_color;
  }

  void UpdateMeshes(QRhiResourceUpdateBatch& updates) {
    std::map<MeshKey, GpuMesh> used;
    std::map<ColoredKey, GpuMesh> used_colored;
    std::map<MeshPtr, GpuEdges> used_edges;
    const std::vector<Color> states =
        frame_.paint_layer == PaintLayer::kColors
            ? frame_.scene->filaments
            : std::vector<Color>{ToColor(frame_.here_color), ToColor(frame_.not_here_color)};
    if (colored_filaments_ != states) {
      colored_.clear();
      colored_filaments_ = states;
    }
    for (const Object& object : frame_.scene->objects) {
      for (const Part& part : object.parts) {
        const auto key = ColoredKeyOf(part);
        if (key && frame_.style != ViewStyle::kWireframe) {
          KeepOrMake(colored_, used_colored, *key, [&] { return UploadColored(updates, *key); });
        }
        const bool shows_edges = ShowsEdgesOf(part, IsEdited(object, part));
        if (shows_edges) {
          KeepOrMake(edges_, used_edges, part.mesh,
                     [&] { return UploadEdges(updates, *part.mesh); });
        }
        if (!key || shows_edges || frame_.cut || frame_.split) {
          const MeshKey mesh = MeshKeyOf(part);
          KeepOrMake(meshes_, used, mesh, [&] { return UploadPlain(updates, mesh); });
        }
      }
    }
    std::erase_if(inside_out_, [&](const auto& entry) {
      return !frame_.overhangs || std::ranges::none_of(frame_.scene->objects, [&](const Object& o) {
        return std::ranges::any_of(o.parts,
                                   [&](const Part& part) { return part.mesh == entry.first; });
      });
    });
    // What is left in the old maps is no longer shown.
    meshes_ = std::move(used);
    colored_ = std::move(used_colored);
    edges_ = std::move(used_edges);
  }

  template <typename Key, typename Value, typename Make>
  static void KeepOrMake(std::map<Key, Value>& old, std::map<Key, Value>& used, const Key& key,
                         Make make) {
    if (used.contains(key)) {
      return;
    }
    if (auto existing = old.extract(key)) {
      used.insert(std::move(existing));
    } else {
      used.emplace(key, make());
    }
  }

  GpuMesh UploadColored(QRhiResourceUpdateBatch& updates, const ColoredKey& key) {
    SurfaceColorsPtr colors = key.colors;
    if (key.layer != PaintLayer::kColors) {
      Part part;
      part.mesh = key.mesh;
      part.file_data = key.data;
      colors = LayerOf(part, key.layer);
    }
    const ColoredSurface surface =
        MakeColoredSurface(*key.mesh, colors ? *colors : SurfaceColors(), colored_filaments_,
                           ToColor(QColor::fromRgb(key.base)), key.normals.get());
    return UploadMesh(updates, std::as_bytes(std::span(surface.vertices)), surface.triangles);
  }

  GpuMesh UploadPlain(QRhiResourceUpdateBatch& updates, const MeshKey& key) {
    const auto& [mesh, normals] = key;
    if (!normals) {
      const std::vector<ShadedVertex> vertices = FlatVertices(*mesh);
      return UploadMesh(updates, std::as_bytes(std::span(vertices)), mesh->triangles());
    }
    const ShadedSurface surface = MakeShadedSurface(*mesh, *normals);
    return UploadMesh(updates, std::as_bytes(std::span(surface.vertices)), surface.triangles);
  }

  GpuMesh UploadMesh(QRhiResourceUpdateBatch& updates, std::span<const std::byte> vertices,
                     std::span<const Triangle> triangles) {
    GpuMesh result;
    result.vertices = Upload(updates, QRhiBuffer::VertexBuffer, vertices);
    result.indices = Upload(updates, QRhiBuffer::IndexBuffer, std::as_bytes(triangles));
    if (result.vertices && result.indices) {
      result.index_count = static_cast<quint32>(triangles.size() * 3);
    }
    return result;
  }

  GpuEdges UploadEdges(QRhiResourceUpdateBatch& updates, const Mesh& mesh) {
    const std::vector<std::array<std::uint32_t, 2>> edges = MeshEdges(mesh);
    GpuEdges result;
    result.indices = Upload(updates, QRhiBuffer::IndexBuffer, std::as_bytes(std::span(edges)));
    result.index_count = result.indices ? static_cast<quint32>(edges.size() * 2) : 0;
    return result;
  }

  GpuOverlay UploadOverlay(QRhiResourceUpdateBatch& updates,
                           const std::vector<OverlayVertex>& vertices) {
    GpuOverlay result;
    if (!vertices.empty()) {
      result.vertices =
          Upload(updates, QRhiBuffer::VertexBuffer, std::as_bytes(std::span(vertices)));
      result.vertex_count = result.vertices ? static_cast<quint32>(vertices.size()) : 0;
    }
    return result;
  }

  void UpdateOverlays(QRhiResourceUpdateBatch& updates) {
    std::map<std::shared_ptr<const MeshReport>, Overlay> used;
    if (frame_.reports && frame_.shows_faults) {
      for (const auto& [mesh, report] : *frame_.reports) {
        KeepOrMake(overlays_, used, report, [&, &checked = report] {
          Overlay overlay{
              .holes = UploadOverlay(updates, HoleOverlay(*checked)),
              .crowded_edges = UploadOverlay(updates, LineOverlay(checked->crowded_edges)),
              .crossings = {}};
          if (checked->crossings) {
            overlay.crossings = UploadOverlay(updates, LineOverlay(checked->crossings->lines));
          }
          return overlay;
        });
      }
    }
    overlays_ = std::move(used);
  }

  // Lists what to draw, and writes the uniforms for each.
  void UpdateItems(QRhiResourceUpdateBatch& updates) {
    const Scene& scene = *frame_.scene;
    grid_slots_.clear();
    ground_slots_.clear();
    box_slots_.clear();
    plain_items_.clear();
    colored_items_.clear();
    see_through_items_.clear();
    cap_items_.clear();
    edge_items_.clear();
    overlay_items_.clear();

    constexpr std::size_t kMostPatches = 6;
    std::size_t slots_needed = kMostPatches + scene.plates.size() + frame_.selection.size() +
                               handle_overlays_.size() * 2 + outlines_.size() +
                               frame_.highlights.size() * 5 + frame_.boxes.size();
    for (const Object& object : scene.objects) {
      // The part, its edges, its three kinds of faults, and two for where it is cut.
      slots_needed += object.instances.size() * object.parts.size() * 7;
    }
    if (frame_.split) {
      // Twice as much, as there are two pieces, and two lines for each.
      slots_needed = slots_needed * 2 + 4;
    }
    ReserveUniforms(static_cast<quint32>(slots_needed));

    Bounds visible = scene.PlateBounds();
    if (frame_.plate_look.shows_height) {
      visible.maximum.z = scene.bed.height_mm;
    }
    if (const auto bounds = scene.WorldBounds()) {
      visible = visible.MergedWith(*bounds);
    }
    double radius = Length(visible.center() - frame_.camera.target) + Length(visible.size()) / 2 +
                    (frame_.split ? frame_.split->gap_mm : 0);
    const std::vector<GroundItem> patches = GroundItems();
    for (const GroundItem& item : patches) {
      const Vec3d middle = item.patch.place.TransformPoint({0.5, 0.5, 0});
      // Its corners can't be seen.
      radius = std::max(radius, Length(middle - frame_.camera.target) + item.patch.size_mm / 2);
    }
    const QSizeF size = QSizeF(renderTarget()->pixelSize()) / frame_.pixels_per_point;
    const double aspect = size.width() / std::max(size.height(), 1.0);
    const QMatrix4x4 projection =
        rhi_->clipSpaceCorrMatrix() * ToQt(frame_.camera.ProjectionMatrix(aspect, radius));
    const Matrix4 view = frame_.camera.ViewMatrix();
    const std::array<float, 4> view_info = {
        static_cast<float>(size.width()), static_cast<float>(size.height()),
        frame_.camera.projection == Projection::kOrthographic ? 1.0F : 0.0F,
        frame_.pixels_per_point};
    constexpr float kRim = 2;
    constexpr float kHandleThickness = 1.4F;
    const Uniforms overhangs = OverhangUniforms(frame_.overhangs, view);
    quint32 slot = 0;
    const auto write =
        [&](const Matrix4& world, const QColor& color, const std::array<float, 4>& cut = kNoCut,
            Pattern pattern = Pattern::kNone, float outside = 0, float thickness = 1) {
          const Uniforms uniforms = MakeUniforms(overhangs, projection, view * world, color,
                                                 view_info, cut, pattern, outside, thickness);
          updates.updateDynamicBuffer(uniforms_.get(), slot * uniform_stride_, sizeof(Uniforms),
                                      &uniforms);
          return slot++;
        };

    // Lines with a rim in the color of the background, so that they are seen on every color.
    const auto add_with_rim = [&](const GpuOverlay& lines, const QColor& color, float thickness,
                                  bool is_hidden_behind) {
      if (lines.vertex_count > 0) {
        for (const auto& [shown, scale] :
             {std::pair(frame_.background_color, thickness * kRim), std::pair(color, thickness)}) {
          overlay_items_.push_back({&lines,
                                    write(Matrix4(), shown, kNoCut, Pattern::kNone, 0, scale),
                                    is_hidden_behind});
        }
      }
    };

    for (const GroundItem& item : patches) {
      ground_slots_.push_back(write(item.patch.place, item.color, item.numbers));
    }
    const bool shows_plates = !frame_.ground || !frame_.ground->replaces_plates;
    for (std::size_t i = 0; i < scene.plates.size() && shows_plates; ++i) {
      grid_slots_.push_back(write(Matrix4::Translation(scene.PlateOrigin(i)), frame_.grid_color));
    }
    for (const Object& object : scene.objects) {
      for (std::size_t i = 0; i < object.instances.size(); ++i) {
        if (frame_.hidden.contains({object.id, i})) {
          continue;
        }
        const Matrix4 world = scene.WorldTransform(object.instances[i]);
        const std::vector<Piece> pieces = PiecesOf({object.id, i});
        for (const Part& part : object.parts) {
          for (const Piece& piece : pieces) {
            const bool is_edited = IsEdited(object, part) && frame_.edited->copy.index == i;
            AddPart(part, piece, piece.shift * world * part.transform, view, is_edited, write);
          }
        }
        if (frame_.selection.contains({object.id, i})) {
          box_slots_.push_back(write(BoxTransform(scene.WorldBounds(object, object.instances[i])),
                                     frame_.selection_color));
        }
      }
    }
    for (const FrameBox& box : frame_.boxes) {
      box_slots_.push_back(write(BoxTransform(box.bounds), box.color));
    }
    std::ranges::stable_sort(see_through_items_, {}, &SeeThroughItem::depth);
    if (frame_.split && split_lines_.vertex_count > 0) {
      constexpr float kHiddenLineAlpha = 0.35F;
      QColor hidden = frame_.split->line_color;
      hidden.setAlphaF(kHiddenLineAlpha);
      for (const Piece& piece : SplitPieces(*frame_.split)) {
        overlay_items_.push_back({&split_lines_, write(piece.shift, hidden)});
        overlay_items_.push_back(
            {&split_lines_, write(piece.shift, frame_.split->line_color), true});
        if (frame_.split->gap_mm == 0) {
          break;  // The other is at the same place.
        }
      }
    }
    for (const Highlight& highlight : frame_.highlights) {
      const GpuOverlay& overlay = highlights_.at(highlight.facets);
      if (overlay.vertex_count > 0) {
        const bool is_selection = highlight.border != nullptr;
        overlay_items_.push_back({&overlay,
                                  write(Matrix4(), highlight.color, kNoCut,
                                        is_selection ? Pattern::kSelected : Pattern::kNone),
                                  is_selection});
      }
      if (highlight.border) {
        add_with_rim(borders_.at(highlight.border), highlight.color, 1, true);
      }
    }
    for (const Highlight& highlight : frame_.highlights) {
      if (highlight.points) {
        add_with_rim(points_.at(highlight.points), highlight.color, 1, true);
      }
    }
    for (std::size_t i = 0; i < outlines_.size(); ++i) {
      if (outlines_[i].vertex_count > 0) {
        overlay_items_.push_back({&outlines_[i], write(Matrix4(), frame_.outlines[i].color)});
      }
    }
    // Last, so that they are on top.
    for (const HandleOverlay& entry : handle_overlays_) {
      add_with_rim(entry.lines, HandleColor(entry.handle), kHandleThickness, false);
    }
  }

  // The two sides of what is being split.
  static std::array<Piece, 2> SplitPieces(const SplitLook& split) {
    const auto piece = [&](double side, bool is_kept) {
      // Only one side moves, so that the other doesn't sink into the plate.
      const Vec3d shift = split.plane.normal * (side > 0 ? split.gap_mm : 0);
      Piece result{.shift = Matrix4::Translation(shift),
                   .cut = Cut{split.plane.point + shift, split.plane.normal * -side},
                   .is_removed = !is_kept,
                   .split = &split};
      if (!is_kept) {
        result.pattern = Pattern::kStripes;
      } else if (side > 0 && split.keeps_below) {
        result.pattern = Pattern::kDots;
      }
      return result;
    };
    return {piece(1, split.keeps_above), piece(-1, split.keeps_below)};
  }

  std::vector<Piece> PiecesOf(const InstanceId& id) const {
    if (frame_.split && frame_.split->objects.contains(id)) {
      const std::array<Piece, 2> pieces = SplitPieces(*frame_.split);
      return {pieces.begin(), pieces.end()};
    }
    return {Piece{.shift = {}, .cut = frame_.cut}};
  }

  // Lists what to draw for a piece of a part. `write` writes uniforms, and returns their slot.
  template <typename Write>
  void AddPart(const Part& part, const Piece& piece, const Matrix4& transform, const Matrix4& view,
               bool is_edited, const Write& write) {
    constexpr float kSeeThroughAlpha = 0.35F;
    constexpr float kXrayAlpha = 0.25F;
    constexpr float kCapAlpha = 0.6F;
    constexpr float kRemovedAlpha = 0.3F;
    constexpr float kDimmedAlpha = 0.12F;
    const bool is_dimmed = frame_.edited && !is_edited;
    const std::array<float, 4> cut = piece.cut ? CutInView(*piece.cut, view) : kNoCut;
    const bool is_xray = frame_.style == ViewStyle::kXray;
    const bool is_solid = is_edited || (part.role == PartRole::kNormal && !is_xray &&
                                        !piece.is_removed && !is_dimmed);
    QColor color = ColorOf(part);
    if (!is_solid) {
      color.setAlphaF(is_dimmed          ? kDimmedAlpha
                      : is_xray          ? kXrayAlpha
                      : piece.is_removed ? kRemovedAlpha
                                         : kSeeThroughAlpha);
    }
    if (frame_.style != ViewStyle::kWireframe) {
      const bool shows_painting = piece.split == nullptr || piece.split->shows_painting;
      const auto key = shows_painting ? ColoredKeyOf(part) : std::nullopt;
      const MeshItem item{key ? &colored_.at(*key) : &meshes_.at(MeshKeyOf(part)),
                          write(transform, color, cut, piece.pattern, OutsideOf(part, transform))};
      if (is_solid) {
        (key ? colored_items_ : plain_items_).push_back(item);
      } else {
        const Vec3d middle = part.mesh->bounds().center();
        see_through_items_.push_back(
            {item, key.has_value(), (view * transform).TransformPoint(middle).z});
      }
    }
    // Both sides of a split without a gap hide each other's.
    const bool is_open = piece.split == nullptr || piece.split->gap_mm > 0 ||
                         piece.split->keeps_above != piece.split->keeps_below;
    if (const auto cap = is_open && !piece.is_removed && !is_dimmed
                             ? CapTransform(part, piece.cut, transform)
                             : std::nullopt) {
      if (piece.split != nullptr && piece.split->inside_color &&
          frame_.paint_layer == PaintLayer::kColors) {
        color = *piece.split->inside_color;
      }
      color.setAlphaF(is_solid ? 1 : kCapAlpha);
      cap_items_.push_back(
          {{&meshes_.at(MeshKeyOf(part)), write(transform, color, cut)}, write(*cap, color)});
    }
    if (!is_dimmed && ShowsEdgesOf(part, is_edited)) {
      QColor edge_color = frame_.edge_color;
      if (piece.is_removed) {
        edge_color.setAlphaF(edge_color.alphaF() * kRemovedAlpha);
      }
      edge_items_.push_back(
          {&meshes_.at(MeshKeyOf(part)), &edges_.at(part.mesh), write(transform, edge_color, cut)});
    }
    if (is_dimmed) {
      return;
    }
    AddOverlays(part.mesh, [&](const QColor& shown) { return write(transform, shown, cut); });
  }

  // Where the outside of a part is, as in Uniforms::pattern. 0 if its overhangs aren't marked.
  float OutsideOf(const Part& part, const Matrix4& transform) {
    if (!frame_.overhangs || part.role != PartRole::kNormal) {
      return 0;
    }
    const auto known = inside_out_.find(part.mesh);
    const bool is_inside_out = known != inside_out_.end()
                                   ? known->second
                                   : (inside_out_[part.mesh] = IsInsideOut(*part.mesh));
    return is_inside_out == (Determinant(transform) < 0) ? 1.0F : -1.0F;
  }

  QColor HandleColor(Handle handle) const {
    if (frame_.active_handle == handle) {
      return frame_.active_handle_color;
    }
    switch (handle) {
      case Handle::kX:
        return frame_.x_axis_color;
      case Handle::kY:
        return frame_.y_axis_color;
      case Handle::kZ:
        return frame_.z_axis_color;
      case Handle::kPlate:
        break;
    }
    return frame_.edge_color;
  }

  // They are few, and handles change with the camera.
  void UpdateHandles(QRhiResourceUpdateBatch& updates) {
    const auto lines = frame_.split ? frame_.split->lines : nullptr;
    if (lines != split_lines_source_) {
      // These can be many, so they are only made when they change.
      std::vector<OverlayVertex> vertices;
      if (lines) {
        for (const auto& [from, to] :
             std::span(*lines).first(std::min(lines->size(), kMaxOverlayLines))) {
          AddLine(vertices, ToFloat(from), ToFloat(to));
        }
      }
      split_lines_ = UploadOverlay(updates, vertices);
      split_lines_source_ = lines;
    }
    std::map<std::shared_ptr<const std::vector<Facet>>, GpuOverlay> used;
    for (const Highlight& highlight : frame_.highlights) {
      KeepOrMake(highlights_, used, highlight.facets, [&] {
        std::vector<OverlayVertex> vertices;
        vertices.reserve(highlight.facets->size() * 3);
        for (const Facet& facet : *highlight.facets) {
          // Which corner it is, for lines along the sides.
          constexpr std::array<std::array<float, 2>, 3> kCorners = {{{1, 0}, {0, 1}, {0, 0}}};
          for (std::size_t i = 0; i < 3; ++i) {
            const Vec3f place = ToFloat(facet.at(i));
            vertices.push_back({place, place, highlight.border ? kCorners.at(i) : kCorners[2]});
          }
        }
        return UploadOverlay(updates, vertices);
      });
    }
    highlights_ = std::move(used);
    std::map<std::shared_ptr<const std::vector<std::array<Vec3d, 2>>>, GpuOverlay> used_borders;
    for (const Highlight& highlight : frame_.highlights) {
      if (highlight.border) {
        KeepOrMake(borders_, used_borders, highlight.border, [&] {
          std::vector<OverlayVertex> vertices;
          for (const auto& [from, to] : *highlight.border) {
            AddLine(vertices, ToFloat(from), ToFloat(to));
          }
          return UploadOverlay(updates, vertices);
        });
      }
    }
    borders_ = std::move(used_borders);
    std::map<std::shared_ptr<const std::vector<Vec3d>>, GpuOverlay> used_points;
    for (const Highlight& highlight : frame_.highlights) {
      if (highlight.points) {
        KeepOrMake(points_, used_points, highlight.points, [&] {
          std::vector<OverlayVertex> vertices;
          for (const Vec3d& point : *highlight.points) {
            AddPoint(vertices, ToFloat(point));
          }
          return UploadOverlay(updates, vertices);
        });
      }
    }
    points_ = std::move(used_points);
    outlines_.clear();
    for (const Outline& outline : frame_.outlines) {
      std::vector<OverlayVertex> vertices;
      for (const auto& [from, to] : outline.lines) {
        AddLine(vertices, ToFloat(from), ToFloat(to));
      }
      for (const Vec3d& marker : outline.markers) {
        AddMarker(vertices, ToFloat(marker));
      }
      outlines_.push_back(UploadOverlay(updates, vertices));
    }
    handle_overlays_.clear();
    for (const Handle handle : {Handle::kPlate, Handle::kX, Handle::kY, Handle::kZ}) {
      std::vector<OverlayVertex> vertices;
      for (const HandleLine& line : frame_.handles) {
        if (line.handle == handle) {
          AddLine(vertices, ToFloat(line.from), ToFloat(line.to));
        }
      }
      handle_overlays_.push_back({handle, UploadOverlay(updates, vertices)});
    }
  }

  // Lists the faults of a mesh. `write` takes a color, and returns the slot of its uniforms.
  template <typename Write>
  void AddOverlays(const MeshPtr& mesh, const Write& write) {
    if (!frame_.reports || !frame_.shows_faults) {
      return;
    }
    const auto report = frame_.reports->find(mesh);
    if (report == frame_.reports->end()) {
      return;
    }
    const Overlay& overlay = overlays_.at(report->second);
    for (const auto& [lines, color] : {std::pair(&overlay.crossings, frame_.crossing_color),
                                       std::pair(&overlay.crowded_edges, frame_.crowded_edge_color),
                                       std::pair(&overlay.holes, frame_.hole_color)}) {
      if (lines->vertex_count > 0) {
        overlay_items_.push_back({lines, write(color)});
      }
    }
  }

  // From a square with corners at 0 and 1 to one that covers where the cut goes through a part.
  // Nothing if there is nothing to fill.
  std::optional<Matrix4> CapTransform(const Part& part, const std::optional<Cut>& cut,
                                      const Matrix4& world) const {
    if (!cut || part.role != PartRole::kNormal || frame_.style == ViewStyle::kWireframe) {
      return std::nullopt;
    }
    if (frame_.reports) {
      // It has no inside if it isn't closed.
      const auto report = frame_.reports->find(part.mesh);
      if (report != frame_.reports->end() && !report->second->holes.empty()) {
        return std::nullopt;
      }
    }
    TiltedPlane plane{.point = cut->point};
    plane.SetArrow(cut->normal);
    const Matrix4 frame = plane.Frame();
    const std::optional<Matrix4> plane_from_world = frame.Inverse();
    if (!plane_from_world) {
      return std::nullopt;
    }
    const Bounds bounds = part.mesh->bounds().Transformed(*plane_from_world * world);
    if (bounds.minimum.z >= 0 || bounds.maximum.z <= 0) {
      return std::nullopt;
    }
    Matrix4 covering = Matrix4::Translation({bounds.minimum.x, bounds.minimum.y, 0});
    covering.at(0, 0) = bounds.size().x;
    covering.at(1, 1) = bounds.size().y;
    return frame * covering;
  }

  // From a box with corners at 0 and 1 to one just outside `bounds`.
  struct GroundItem {
    GroundPatch patch;
    QColor color;
    std::array<float, 4> numbers;  // As ground.vert says.
  };
  std::vector<GroundItem> GroundItems() const {
    std::vector<GroundItem> result;
    if (!frame_.ground) {
      return result;
    }
    const GroundFrame& ground = *frame_.ground;
    const float least = ground.has_smaller_steps ? -3 : 0;
    for (const auto& [axis, is_shown] :
         {std::pair{Axis::kZ, ground.shows_grid}, std::pair{Axis::kY, ground.shows_front_grid},
          std::pair{Axis::kX, ground.shows_side_grid}}) {
      if (is_shown) {
        const GroundPatch patch = PatchOfGrid(frame_.camera, ground.frame, axis, ground.step_mm);
        result.push_back(
            {patch,
             frame_.grid_color,
             {static_cast<float>(ground.step_mm), least, static_cast<float>(patch.grid_x_mm),
              static_cast<float>(patch.grid_y_mm)}});
      }
    }
    if (ground.shows_axes) {
      for (const auto& [axis, color] :
           {std::pair{Axis::kX, frame_.x_axis_color}, std::pair{Axis::kY, frame_.y_axis_color},
            std::pair{Axis::kZ, frame_.z_axis_color}}) {
        result.push_back({PatchOfAxis(frame_.camera, ground.frame, axis), color, {0, 0, 0, 0}});
      }
    }
    return result;
  }

  static Matrix4 BoxTransform(const Bounds& bounds) {
    const double gap = Length(bounds.size()) * 0.005;
    Matrix4 result = Matrix4::Translation(bounds.minimum - Vec3d{gap, gap, gap});
    result.at(0, 0) = bounds.size().x + 2 * gap;
    result.at(1, 1) = bounds.size().y + 2 * gap;
    result.at(2, 2) = bounds.size().z + 2 * gap;
    return result;
  }

  ViewportFrame frame_;
  QRhi* rhi_ = nullptr;
  int sample_count_ = 0;

  QRhiViewport viewport_;

  std::map<MeshKey, GpuMesh> meshes_;
  std::map<ColoredKey, GpuMesh> colored_;
  std::map<MeshPtr, bool> inside_out_;    // Only while overhangs are marked.
  std::vector<Color> colored_filaments_;  // That colored_ was made with.
  std::map<MeshPtr, GpuEdges> edges_;     // Only while they are shown.
  std::map<std::shared_ptr<const MeshReport>, Overlay> overlays_;
  std::vector<HandleOverlay> handle_overlays_;
  std::vector<GpuOverlay> outlines_;  // For frame_.outlines.
  std::map<std::shared_ptr<const std::vector<Facet>>, GpuOverlay> highlights_;
  std::map<std::shared_ptr<const std::vector<std::array<Vec3d, 2>>>, GpuOverlay> borders_;
  std::map<std::shared_ptr<const std::vector<Vec3d>>, GpuOverlay> points_;
  GpuOverlay split_lines_;  // Made from split_lines_source_.
  std::shared_ptr<const std::vector<std::array<Vec3d, 2>>> split_lines_source_;
  std::unique_ptr<QRhiBuffer> box_;
  std::unique_ptr<QRhiBuffer> square_;
  std::unique_ptr<QRhiGraphicsPipeline> ground_pipeline_;
  std::unique_ptr<QRhiBuffer> grid_;
  quint32 grid_points_ = 0;
  Bed grid_bed_;  // What grid_ shows.
  PlateLook grid_look_;

  std::vector<quint32> grid_slots_;
  std::vector<quint32> ground_slots_;
  std::vector<quint32> box_slots_;
  std::vector<MeshItem> plain_items_;
  std::vector<MeshItem> colored_items_;
  std::vector<SeeThroughItem> see_through_items_;  // From far to near.
  std::vector<CapItem> cap_items_;
  std::vector<EdgeItem> edge_items_;
  std::vector<OverlayItem> overlay_items_;

  // Many sets of uniforms, whose numbers are called slots. Pipelines use the bindings, so they are
  // listed, and with that destroyed, in this order.
  std::unique_ptr<QRhiBuffer> uniforms_;
  quint32 uniform_capacity_ = 0;
  quint32 uniform_stride_ = 0;
  std::unique_ptr<QRhiShaderResourceBindings> bindings_;
  std::unique_ptr<QRhiGraphicsPipeline> mesh_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> colored_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> see_through_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> colored_see_through_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> overlay_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> surface_line_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> line_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> edge_pipeline_;  // The same, for vertices of meshes.
  std::unique_ptr<QRhiGraphicsPipeline> counting_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> cap_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> see_through_cap_pipeline_;
};

}  // namespace

std::unique_ptr<QQuickRhiItemRenderer> CreateViewportRenderer() {
  return std::make_unique<ViewportRenderer>();
}

QString GraphicsDeviceName(QQuickWindow& window) {
  QRhi* rhi = window.rhi();
  return rhi != nullptr ? QString::fromUtf8(rhi->driverInfo().deviceName) : QString();
}

}  // namespace mulciber
