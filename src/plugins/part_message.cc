#include "plugins/part_message.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <utility>

#include "core/view/colored_surface.h"

namespace mulciber {

void ExpectFromPlugin(bool condition) {
  if (!condition) {
    throw PluginFailure(LoadError::Kind::kDamaged);
  }
}

bool Mirrors(const Matrix4& matrix) {
  return Dot(Cross(matrix.TransformVector({1, 0, 0}), matrix.TransformVector({0, 1, 0})),
             matrix.TransformVector({0, 0, 1})) < 0;
}

std::vector<Vec3f> MovedVertices(const Mesh& mesh, const Matrix4& matrix) {
  std::vector<Vec3f> result;
  result.reserve(mesh.vertices().size());
  for (const Vec3f& vertex : mesh.vertices()) {
    const Vec3f moved = ToFloat(matrix.TransformPoint(ToDouble(vertex)));
    if (!std::isfinite(moved.x) || !std::isfinite(moved.y) || !std::isfinite(moved.z)) {
      throw PluginFailure(LoadError::Kind::kImportFailed);
    }
    result.push_back(moved);
  }
  return result;
}

bool SendPart(WorkerProcess& worker, const Part& part, const Matrix4& to_world,
              std::span<const Color> filaments, PartHeader header) {
  const Mesh& mesh = *part.mesh;
  const std::vector<Vec3f> vertices = MovedVertices(mesh, to_world);
  const bool has_colors = part.surface && !part.surface->empty();
  CornerColors colors;
  if (has_colors) {
    // Whatever has no color of its own gets that of the part.
    colors = MakeCornerColors(mesh, *part.surface, filaments, Color{0, 0, 0, 0});
  }
  std::vector<Triangle> triangles(mesh.triangles().begin(), mesh.triangles().end());
  if (Mirrors(to_world)) {
    for (std::size_t i = 0; i < triangles.size(); ++i) {
      std::swap(triangles[i][1], triangles[i][2]);
      if (has_colors) {
        std::swap(colors.triangles[i][1], colors.triangles[i][2]);
      }
    }
  }
  header.has_color = part.color ? 1 : 0;
  header.has_corner_colors = has_colors ? 1 : 0;
  header.name_length = static_cast<std::uint32_t>(part.name.size());
  header.vertex_count = vertices.size();
  header.triangle_count = triangles.size();
  if (part.color) {
    header.color = {part.color->red, part.color->green, part.color->blue, part.color->alpha};
  }
  static_assert(sizeof(Color) == 4 && sizeof(Vec3f) == 12 && sizeof(Triangle) == 12);
  worker.Send(
      MessageType::kPart,
      {std::as_bytes(std::span(&header, 1)), std::as_bytes(std::span(part.name)),
       std::as_bytes(std::span(vertices)), std::as_bytes(std::span(triangles)),
       has_colors ? std::as_bytes(std::span(colors.triangles)) : std::span<const std::byte>()});
  return !colors.is_approximate;
}

PartMessage ReadPartMessage(WorkerProcess& worker, std::uint64_t length) {
  constexpr std::uint64_t kMaxCount = std::numeric_limits<std::uint32_t>::max();
  ExpectFromPlugin(length >= sizeof(PartHeader));
  PartMessage result;
  result.header = worker.ReadItem<PartHeader>();
  const PartHeader& header = result.header;
  ExpectFromPlugin(header.vertex_count <= kMaxCount && header.triangle_count <= kMaxCount);
  const std::uint64_t corner_colors = header.has_corner_colors != 0 ? header.triangle_count : 0;
  const std::uint64_t filaments = header.has_triangle_filaments != 0 ? header.triangle_count : 0;
  ExpectFromPlugin(length == sizeof(PartHeader) + header.name_length +
                                 header.vertex_count * sizeof(Vec3f) +
                                 header.triangle_count * sizeof(Triangle) +
                                 corner_colors * sizeof(std::array<Color, 3>) +
                                 filaments * sizeof(std::uint32_t));
  result.name = worker.ReadShortText(header.name_length);
  result.vertices = worker.ReadList<Vec3f>(header.vertex_count);
  result.triangles = worker.ReadList<Triangle>(header.triangle_count);
  result.corner_colors = worker.ReadList<std::array<Color, 3>>(corner_colors);
  result.filaments = worker.ReadList<std::uint32_t>(filaments);
  return result;
}

SurfaceColorsPtr SurfaceWith(std::span<const std::array<Color, 3>> corner_colors) {
  auto surface = std::make_shared<SurfaceColors>();
  for (std::size_t i = 0; i < corner_colors.size(); ++i) {
    if (std::ranges::any_of(corner_colors[i], [](const Color& color) { return color.alpha > 0; })) {
      surface->corners.push_back({static_cast<std::uint32_t>(i), corner_colors[i]});
    }
  }
  return surface->empty() ? nullptr : std::move(surface);
}

CopyMessage ReadCopyMessage(WorkerProcess& worker, std::uint64_t length) {
  constexpr std::size_t kNumbers = 12;
  ExpectFromPlugin(length == sizeof(std::uint64_t) + kNumbers * sizeof(double));
  CopyMessage result;
  result.object = worker.ReadItem<std::uint64_t>();
  const auto numbers = worker.ReadItem<std::array<double, kNumbers>>();
  ExpectFromPlugin(
      std::ranges::all_of(numbers, [](double number) { return std::isfinite(number); }));
  for (std::size_t i = 0; i < kNumbers; ++i) {
    result.transform.at(i / 4, i % 4) = numbers[i];
  }
  return result;
}

}  // namespace mulciber
