#include "render/viewport_renderer.h"

#include <rhi/qrhi.h>

#include <QFile>
#include <QMatrix4x4>
#include <QSize>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace mulciber {
namespace {

// Matches the block in the shaders, which has std140 layout.
struct Uniforms {
  std::array<float, 16> clip_from_model;
  std::array<float, 16> view_from_model;
  std::array<float, 4> color;
};
static_assert(sizeof(Uniforms) == 144);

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
                      const QColor& color) {
  Uniforms result{};
  const QMatrix4x4 view = ToQt(view_from_model);
  std::ranges::copy(std::span(view.constData(), 16), result.view_from_model.begin());
  const QMatrix4x4 clip = clip_from_view * view;
  std::ranges::copy(std::span(clip.constData(), 16), result.clip_from_model.begin());
  result.color = {color.redF(), color.greenF(), color.blueF(), color.alphaF()};
  return result;
}

// Pairs of points: a line every 10 mm in both directions, around the origin.
std::vector<Vec3f> MakeGrid(double size_mm) {
  constexpr double kStepMm = 10;
  const double half = size_mm / 2;
  const int steps = static_cast<int>(std::floor(half / kStepMm));
  std::vector<double> offsets = {-half, half};
  for (int i = -steps; i <= steps; ++i) {
    offsets.push_back(i * kStepMm);
  }
  std::vector<Vec3f> points;
  points.reserve(offsets.size() * 4);
  for (const double offset : offsets) {
    points.push_back(ToFloat({offset, -half, 0}));
    points.push_back(ToFloat({offset, half, 0}));
    points.push_back(ToFloat({-half, offset, 0}));
    points.push_back(ToFloat({half, offset, 0}));
  }
  return points;
}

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
    grid_.reset();
    line_pipeline_.reset();
    mesh_pipeline_.reset();
    bindings_.reset();
    uniforms_.reset();
    uniform_capacity_ = 0;
    uniform_stride_ = static_cast<quint32>(rhi_->ubufAligned(sizeof(Uniforms)));
    ReserveUniforms(16);
    mesh_pipeline_ = CreatePipeline(QStringLiteral("mesh"), QRhiGraphicsPipeline::Triangles);
    line_pipeline_ = CreatePipeline(QStringLiteral("line"), QRhiGraphicsPipeline::Lines);
  }

  void synchronize(QQuickRhiItem* item) override {
    if (const auto* source = dynamic_cast<const ViewportFrameSource*>(item)) {
      frame_ = source->frame();
    }
  }

  void render(QRhiCommandBuffer* commands) override {
    QRhiResourceUpdateBatch* updates = rhi_->nextResourceUpdateBatch();
    const bool ready = frame_.scene != nullptr && mesh_pipeline_ && line_pipeline_;
    if (ready) {
      UpdateGrid(*updates);
      UpdateMeshes(*updates);
      UpdateUniforms(*updates);
    }

    const QSize size = renderTarget()->pixelSize();
    commands->beginPass(renderTarget(), frame_.background_color, {1.0F, 0}, updates);
    if (ready) {
      const QRhiViewport viewport(0, 0, static_cast<float>(size.width()),
                                  static_cast<float>(size.height()));
      commands->setGraphicsPipeline(line_pipeline_.get());
      commands->setViewport(viewport);
      BindUniforms(*commands, 0);
      const QRhiCommandBuffer::VertexInput grid(grid_.get(), 0);
      commands->setVertexInput(0, 1, &grid);
      commands->draw(grid_points_);

      commands->setGraphicsPipeline(mesh_pipeline_.get());
      commands->setViewport(viewport);
      quint32 slot = 1;
      for (const Object& object : frame_.scene->objects) {
        BindUniforms(*commands, slot++);
        const GpuMesh& mesh = meshes_.at(object.mesh);
        if (mesh.index_count == 0) {
          continue;
        }
        const QRhiCommandBuffer::VertexInput vertices(mesh.vertices.get(), 0);
        commands->setVertexInput(0, 1, &vertices, mesh.indices.get(), 0,
                                 QRhiCommandBuffer::IndexUInt32);
        commands->drawIndexed(mesh.index_count);
      }
    }
    commands->endPass();
  }

 private:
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

  // Null if this graphics API has no matching shader.
  std::unique_ptr<QRhiGraphicsPipeline> CreatePipeline(const QString& shader,
                                                       QRhiGraphicsPipeline::Topology topology) {
    std::unique_ptr<QRhiGraphicsPipeline> pipeline(rhi_->newGraphicsPipeline());
    pipeline->setTopology(topology);
    pipeline->setDepthTest(true);
    pipeline->setDepthWrite(true);
    pipeline->setSampleCount(sample_count_);
    QRhiGraphicsPipeline::TargetBlend blend;  // For premultiplied alpha, which is the default.
    blend.enable = true;
    pipeline->setTargetBlends({blend});
    pipeline->setShaderStages(
        {{QRhiShaderStage::Vertex, LoadShader(shader + QStringLiteral(".vert.qsb"))},
         {QRhiShaderStage::Fragment, LoadShader(shader + QStringLiteral(".frag.qsb"))}});
    QRhiVertexInputLayout layout;
    layout.setBindings({{sizeof(Vec3f)}});
    layout.setAttributes({{0, 0, QRhiVertexInputAttribute::Float3, 0}});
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

  void UpdateGrid(QRhiResourceUpdateBatch& updates) {
    if (grid_ && grid_size_mm_ == frame_.plate_size_mm) {
      return;
    }
    const std::vector<Vec3f> points = MakeGrid(frame_.plate_size_mm);
    grid_ = Upload(updates, QRhiBuffer::VertexBuffer, std::as_bytes(std::span(points)));
    grid_points_ = grid_ ? static_cast<quint32>(points.size()) : 0;
    grid_size_mm_ = frame_.plate_size_mm;
  }

  void UpdateMeshes(QRhiResourceUpdateBatch& updates) {
    std::map<MeshPtr, GpuMesh> used;
    for (const Object& object : frame_.scene->objects) {
      if (used.contains(object.mesh)) {
        continue;
      }
      if (auto existing = meshes_.extract(object.mesh)) {
        used.insert(std::move(existing));
        continue;
      }
      GpuMesh mesh;
      mesh.vertices =
          Upload(updates, QRhiBuffer::VertexBuffer, std::as_bytes(object.mesh->vertices()));
      mesh.indices =
          Upload(updates, QRhiBuffer::IndexBuffer, std::as_bytes(object.mesh->triangles()));
      if (mesh.vertices && mesh.indices) {
        mesh.index_count = static_cast<quint32>(object.mesh->triangles().size() * 3);
      }
      used.emplace(object.mesh, std::move(mesh));
    }
    // What is left in the old map is no longer shown.
    meshes_ = std::move(used);
  }

  void UpdateUniforms(QRhiResourceUpdateBatch& updates) {
    ReserveUniforms(static_cast<quint32>(frame_.scene->objects.size() + 1));

    const double half = frame_.plate_size_mm / 2;
    Bounds visible{{-half, -half, 0}, {half, half, 0}};
    if (const auto bounds = frame_.scene->WorldBounds()) {
      visible = visible.MergedWith(*bounds);
    }
    const double radius =
        Length(visible.center() - frame_.camera.target) + Length(visible.size()) / 2;
    const QSize size = renderTarget()->pixelSize();
    const double aspect = static_cast<double>(size.width()) / std::max(size.height(), 1);
    const QMatrix4x4 projection =
        rhi_->clipSpaceCorrMatrix() * ToQt(frame_.camera.ProjectionMatrix(aspect, radius));
    const Matrix4 view = frame_.camera.ViewMatrix();

    const auto write = [&](quint32 slot, const Uniforms& uniforms) {
      updates.updateDynamicBuffer(uniforms_.get(), slot * uniform_stride_, sizeof(Uniforms),
                                  &uniforms);
    };
    write(0, MakeUniforms(projection, view, frame_.grid_color));
    quint32 slot = 1;
    for (const Object& object : frame_.scene->objects) {
      write(slot++, MakeUniforms(projection, view * object.transform, frame_.object_color));
    }
  }

  ViewportFrame frame_;
  QRhi* rhi_ = nullptr;
  int sample_count_ = 0;

  std::map<MeshPtr, GpuMesh> meshes_;
  std::unique_ptr<QRhiBuffer> grid_;
  quint32 grid_points_ = 0;
  double grid_size_mm_ = 0;

  // One set of uniforms for the grid, then one for each object. Pipelines use the bindings, so they
  // are listed, and with that destroyed, in this order.
  std::unique_ptr<QRhiBuffer> uniforms_;
  quint32 uniform_capacity_ = 0;
  quint32 uniform_stride_ = 0;
  std::unique_ptr<QRhiShaderResourceBindings> bindings_;
  std::unique_ptr<QRhiGraphicsPipeline> mesh_pipeline_;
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
