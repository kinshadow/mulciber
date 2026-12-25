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
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "core/view/colored_surface.h"

namespace mulciber {
namespace {

// Matches the block in the shaders, which has std140 layout.
struct Uniforms {
  std::array<float, 16> clip_from_model;
  std::array<float, 16> view_from_model;
  std::array<float, 4> color;
  std::array<float, 4> view_size;  // Width and height in points. The rest isn't used.
};
static_assert(sizeof(Uniforms) == 160);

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

Uniforms MakeUniforms(const QMatrix4x4& clip_from_view, const Matrix4& view_from_model,
                      const QColor& color, const QSizeF& view_size) {
  Uniforms result{};
  const QMatrix4x4 view = ToQt(view_from_model);
  std::ranges::copy(std::span(view.constData(), 16), result.view_from_model.begin());
  const QMatrix4x4 clip = clip_from_view * view;
  std::ranges::copy(std::span(clip.constData(), 16), result.clip_from_model.begin());
  result.color = {color.redF(), color.greenF(), color.blueF(), color.alphaF()};
  result.view_size = {static_cast<float>(view_size.width()), static_cast<float>(view_size.height()),
                      0, 0};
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

// Limits for meshes that are nothing but holes. The longest come first.
constexpr std::size_t kMaxOverlayLines = 200'000;
constexpr std::size_t kMaxMarkers = 5'000;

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

std::vector<OverlayVertex> CrowdedEdgeOverlay(const MeshReport& report) {
  std::vector<OverlayVertex> vertices;
  for (const auto& [a, b] : std::span(report.crowded_edges)
                                .first(std::min(report.crowded_edges.size(), kMaxOverlayLines))) {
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

// Pairs of points: the outline, and a line every 10 mm in both directions.
std::vector<Vec3f> MakeGrid(double width_mm, double depth_mm) {
  constexpr double kStepMm = 10;
  std::vector<Vec3f> points;
  const auto add_line = [&points](const Vec3d& from, const Vec3d& to) {
    points.push_back(ToFloat(from));
    points.push_back(ToFloat(to));
  };
  for (int i = 0; i * kStepMm < width_mm; ++i) {
    add_line({i * kStepMm, 0, 0}, {i * kStepMm, depth_mm, 0});
  }
  add_line({width_mm, 0, 0}, {width_mm, depth_mm, 0});
  for (int i = 0; i * kStepMm < depth_mm; ++i) {
    add_line({0, i * kStepMm, 0}, {width_mm, i * kStepMm, 0});
  }
  add_line({0, depth_mm, 0}, {width_mm, depth_mm, 0});
  return points;
}

// What a colored surface was made from. When any of it changes, it is made again.
struct ColoredKey {
  MeshPtr mesh;
  SurfaceColorsPtr colors;
  QRgb base = 0;

  friend auto operator<=>(const ColoredKey&, const ColoredKey&) = default;
};

struct Overlay {
  std::shared_ptr<const MeshReport> report;
  GpuOverlay holes;
  GpuOverlay crowded_edges;
};

// One set of uniforms, and what to draw with it. A null pointer means to draw nothing.
struct MeshItem {
  const GpuMesh* mesh = nullptr;
  quint32 slot = 0;
};
struct OverlayItem {
  const GpuOverlay* overlay = nullptr;
  quint32 slot = 0;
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
    overlays_.clear();
    grid_.reset();
    box_.reset();
    line_pipeline_.reset();
    mesh_pipeline_.reset();
    colored_pipeline_.reset();
    see_through_pipeline_.reset();
    overlay_pipeline_.reset();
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
                {0, 1, QRhiVertexInputAttribute::UNormByte4, offsetof(ColoredVertex, color)}});
    const QRhiVertexInputLayout overlay =
        Layout(sizeof(OverlayVertex),
               {{0, 0, QRhiVertexInputAttribute::Float3, offsetof(OverlayVertex, position)},
                {0, 1, QRhiVertexInputAttribute::Float3, offsetof(OverlayVertex, toward)},
                {0, 2, QRhiVertexInputAttribute::Float2, offsetof(OverlayVertex, offset)}});
    mesh_pipeline_ = CreatePipeline(QStringLiteral("mesh"), plain, Depth::kTestAndWrite);
    colored_pipeline_ = CreatePipeline(QStringLiteral("colored"), colored, Depth::kTestAndWrite);
    // Doesn't hide what is behind it, not even in the depth buffer.
    see_through_pipeline_ = CreatePipeline(QStringLiteral("mesh"), plain, Depth::kTest);
    // Seen through everything.
    overlay_pipeline_ = CreatePipeline(QStringLiteral("overlay"), overlay, Depth::kIgnore);
    line_pipeline_ = CreatePipeline(QStringLiteral("line"), plain, Depth::kTestAndWrite,
                                    QRhiGraphicsPipeline::Lines);
  }

  void synchronize(QQuickRhiItem* item) override {
    if (const auto* source = dynamic_cast<const ViewportFrameSource*>(item)) {
      frame_ = source->frame();
    }
  }

  void render(QRhiCommandBuffer* commands) override {
    QRhiResourceUpdateBatch* updates = rhi_->nextResourceUpdateBatch();
    const bool ready = frame_.scene != nullptr && mesh_pipeline_ && colored_pipeline_ &&
                       see_through_pipeline_ && overlay_pipeline_ && line_pipeline_;
    if (ready) {
      UpdateLines(*updates);
      UpdateMeshes(*updates);
      UpdateOverlays(*updates);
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
      DrawMeshes(*commands, *see_through_pipeline_, see_through_items_);
      UsePipeline(*commands, *line_pipeline_);
      DrawLines(*commands, *box_, kBoxPoints, box_slots_);
      UsePipeline(*commands, *overlay_pipeline_);
      for (const OverlayItem& item : overlay_items_) {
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

  static constexpr quint32 kBoxPoints = 24;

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
      if (item.mesh->index_count == 0) {
        continue;
      }
      BindUniforms(commands, item.slot);
      const QRhiCommandBuffer::VertexInput vertices(item.mesh->vertices.get(), 0);
      commands.setVertexInput(0, 1, &vertices, item.mesh->indices.get(), 0,
                              QRhiCommandBuffer::IndexUInt32);
      commands.drawIndexed(item.mesh->index_count);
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
      QRhiGraphicsPipeline::Topology topology = QRhiGraphicsPipeline::Triangles) {
    std::unique_ptr<QRhiGraphicsPipeline> pipeline(rhi_->newGraphicsPipeline());
    pipeline->setTopology(topology);
    pipeline->setDepthTest(depth != Depth::kIgnore);
    pipeline->setDepthWrite(depth == Depth::kTestAndWrite);
    pipeline->setSampleCount(sample_count_);
    QRhiGraphicsPipeline::TargetBlend blend;  // For premultiplied alpha, which is the default.
    blend.enable = true;
    pipeline->setTargetBlends({blend});
    pipeline->setShaderStages(
        {{QRhiShaderStage::Vertex, LoadShader(shader + QStringLiteral(".vert.qsb"))},
         {QRhiShaderStage::Fragment, LoadShader(shader + QStringLiteral(".frag.qsb"))}});
    pipeline->setVertexInputLayout(layout);
    pipeline->setShaderResourceBindings(bindings_.get());
    pipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
    return pipeline->create() ? std::move(pipeline) : nullptr;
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
    const double width = frame_.scene->plate_width_mm;
    const double depth = frame_.scene->plate_depth_mm;
    if (grid_ && grid_width_mm_ == width && grid_depth_mm_ == depth) {
      return;
    }
    const std::vector<Vec3f> points = MakeGrid(width, depth);
    grid_ = Upload(updates, QRhiBuffer::VertexBuffer, std::as_bytes(std::span(points)));
    grid_points_ = grid_ ? static_cast<quint32>(points.size()) : 0;
    grid_width_mm_ = width;
    grid_depth_mm_ = depth;
  }

  // The key of the colors of a part, or nothing if it is drawn in one color.
  std::optional<ColoredKey> ColoredKeyOf(const Part& part) const {
    if (part.role != PartRole::kNormal || part.surface == nullptr) {
      return std::nullopt;
    }
    return ColoredKey{part.mesh, part.surface, ColorOf(part).rgb()};
  }

  QColor ColorOf(const Part& part) const {
    const std::optional<Color> color = frame_.scene->PartColor(part);
    return color ? QColor(color->red, color->green, color->blue) : frame_.object_color;
  }

  void UpdateMeshes(QRhiResourceUpdateBatch& updates) {
    std::map<MeshPtr, GpuMesh> used;
    std::map<ColoredKey, GpuMesh> used_colored;
    if (colored_filaments_ != frame_.scene->filaments) {
      colored_.clear();
      colored_filaments_ = frame_.scene->filaments;
    }
    for (const Object& object : frame_.scene->objects) {
      for (const Part& part : object.parts) {
        if (const auto key = ColoredKeyOf(part)) {
          KeepOrMake(colored_, used_colored, *key, [&] { return UploadColored(updates, *key); });
        } else {
          KeepOrMake(meshes_, used, part.mesh, [&] {
            return UploadMesh(updates, std::as_bytes(part.mesh->vertices()),
                              part.mesh->triangles());
          });
        }
      }
    }
    // What is left in the old maps is no longer shown.
    meshes_ = std::move(used);
    colored_ = std::move(used_colored);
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
    const ColoredSurface surface = MakeColoredSurface(*key.mesh, *key.colors, colored_filaments_,
                                                      ToColor(QColor::fromRgb(key.base)));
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
    std::map<MeshPtr, Overlay> used;
    if (frame_.reports) {
      for (const auto& [mesh, report] : *frame_.reports) {
        KeepOrMake(overlays_, used, mesh, [&, &checked = report] {
          return Overlay{checked, UploadOverlay(updates, HoleOverlay(*checked)),
                         UploadOverlay(updates, CrowdedEdgeOverlay(*checked))};
        });
      }
    }
    overlays_ = std::move(used);
  }

  // Lists what to draw, and writes the uniforms for each.
  void UpdateItems(QRhiResourceUpdateBatch& updates) {
    constexpr float kSeeThroughAlpha = 0.35F;
    const Scene& scene = *frame_.scene;
    grid_slots_.clear();
    box_slots_.clear();
    plain_items_.clear();
    colored_items_.clear();
    see_through_items_.clear();
    overlay_items_.clear();

    std::size_t slots_needed = scene.plates.size() + frame_.selection.size();
    for (const Object& object : scene.objects) {
      // The part and its two kinds of faults.
      slots_needed += object.instances.size() * object.parts.size() * 3;
    }
    ReserveUniforms(static_cast<quint32>(slots_needed));

    Bounds visible = scene.PlateBounds();
    if (const auto bounds = scene.WorldBounds()) {
      visible = visible.MergedWith(*bounds);
    }
    const double radius =
        Length(visible.center() - frame_.camera.target) + Length(visible.size()) / 2;
    const QSizeF size = QSizeF(renderTarget()->pixelSize()) / frame_.pixels_per_point;
    const double aspect = size.width() / std::max(size.height(), 1.0);
    const QMatrix4x4 projection =
        rhi_->clipSpaceCorrMatrix() * ToQt(frame_.camera.ProjectionMatrix(aspect, radius));
    const Matrix4 view = frame_.camera.ViewMatrix();
    quint32 slot = 0;
    const auto write = [&](const Matrix4& world, const QColor& color) {
      const Uniforms uniforms = MakeUniforms(projection, view * world, color, size);
      updates.updateDynamicBuffer(uniforms_.get(), slot * uniform_stride_, sizeof(Uniforms),
                                  &uniforms);
      return slot++;
    };

    for (std::size_t i = 0; i < scene.plates.size(); ++i) {
      grid_slots_.push_back(write(Matrix4::Translation(scene.PlateOrigin(i)), frame_.grid_color));
    }
    for (const Object& object : scene.objects) {
      for (std::size_t i = 0; i < object.instances.size(); ++i) {
        const Matrix4 world = scene.WorldTransform(object.instances[i]);
        for (const Part& part : object.parts) {
          const Matrix4 transform = world * part.transform;
          QColor color = ColorOf(part);
          if (const auto key = ColoredKeyOf(part)) {
            colored_items_.push_back({&colored_.at(*key), write(transform, color)});
          } else if (part.role == PartRole::kNormal) {
            plain_items_.push_back({&meshes_.at(part.mesh), write(transform, color)});
          } else {
            color.setAlphaF(kSeeThroughAlpha);
            see_through_items_.push_back({&meshes_.at(part.mesh), write(transform, color)});
          }
          const auto overlay = overlays_.find(part.mesh);
          if (overlay == overlays_.end()) {
            continue;
          }
          if (overlay->second.holes.vertex_count > 0) {
            overlay_items_.push_back({&overlay->second.holes, write(transform, frame_.hole_color)});
          }
          if (overlay->second.crowded_edges.vertex_count > 0) {
            overlay_items_.push_back(
                {&overlay->second.crowded_edges, write(transform, frame_.crowded_edge_color)});
          }
        }
        if (frame_.selection.contains({object.id, i})) {
          box_slots_.push_back(write(BoxTransform(scene.WorldBounds(object, object.instances[i])),
                                     frame_.selection_color));
        }
      }
    }
  }

  // From a box with corners at 0 and 1 to one just outside `bounds`.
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

  std::map<MeshPtr, GpuMesh> meshes_;
  std::map<ColoredKey, GpuMesh> colored_;
  std::vector<Color> colored_filaments_;  // That colored_ was made with.
  std::map<MeshPtr, Overlay> overlays_;
  std::unique_ptr<QRhiBuffer> box_;
  std::unique_ptr<QRhiBuffer> grid_;
  quint32 grid_points_ = 0;
  double grid_width_mm_ = 0;
  double grid_depth_mm_ = 0;

  std::vector<quint32> grid_slots_;
  std::vector<quint32> box_slots_;
  std::vector<MeshItem> plain_items_;
  std::vector<MeshItem> colored_items_;
  std::vector<MeshItem> see_through_items_;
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
  std::unique_ptr<QRhiGraphicsPipeline> overlay_pipeline_;
  std::unique_ptr<QRhiGraphicsPipeline> line_pipeline_;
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
