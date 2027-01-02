// Writes binary PLY files, with colors if there are any. The assimp plugin reads them.
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include "common/colored_vertices.h"
#include "mulciber_plugin.hpp"

namespace {

using mulciber_plugins::ColoredVertices;
using mulciber_plugins::ColorVertices;
using mulciber_sdk::Job;
using mulciber_sdk::Part;
using mulciber_sdk::PluginError;

const MulciberHost* host = nullptr;

void Append(std::string& bytes, std::uint32_t value) {
  for (unsigned int shift = 0; shift < 32; shift += 8) {
    bytes.push_back(static_cast<char>(value >> shift & 0xFFU));
  }
}

// Collects small writes into large ones.
class Output {
 public:
  explicit Output(const Job& job) : job_(job) {}

  std::string& bytes() {
    constexpr std::size_t kPieceSize = 1 << 20;
    if (bytes_.size() >= kPieceSize) {
      Finish();
    }
    return bytes_;
  }
  void Finish() {
    job_.Write(bytes_);
    bytes_.clear();
  }

 private:
  const Job& job_;
  std::string bytes_;
};

void Export(const Job& job) {
  std::uint64_t vertex_count = 0;
  std::uint64_t triangle_count = 0;
  std::uint32_t object = 0;
  bool has_colors = false;
  const std::uint32_t part_count = job.part_count();
  for (std::uint32_t i = 0; i < part_count; ++i) {
    const Part part = job.GetPart(i, object);
    has_colors = has_colors || part.color != nullptr || !part.corner_colors.empty();
    vertex_count += ColorVertices(part).size();
    triangle_count += part.triangles.size() / 3;
  }
  // Many programs read the numbers of vertices with a sign.
  if (vertex_count > std::numeric_limits<std::int32_t>::max()) {
    throw PluginError(MULCIBER_UNSUPPORTED, "PLY files can't have so many vertices.");
  }

  Output output(job);
  output.bytes() =
      "ply\nformat binary_little_endian 1.0\ncomment From Mulciber, in millimeters\n"
      "element vertex " +
      std::to_string(vertex_count) + "\nproperty float x\nproperty float y\nproperty float z\n" +
      (has_colors ? "property uchar red\nproperty uchar green\nproperty uchar blue\n" : "") +
      "element face " + std::to_string(triangle_count) +
      "\nproperty list uchar int vertex_indices\nend_header\n";
  for (std::uint32_t i = 0; i < part_count; ++i) {
    const ColoredVertices vertices = ColorVertices(job.GetPart(i, object));
    for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex) {
      std::string& bytes = output.bytes();
      for (std::size_t axis = 0; axis < 3; ++axis) {
        Append(bytes, std::bit_cast<std::uint32_t>(vertices.positions[vertex * 3 + axis]));
      }
      for (std::size_t j = 0; has_colors && j < 3; ++j) {
        bytes.push_back(static_cast<char>(vertices.colors[vertex][j]));
      }
    }
    job.ReportProgress(0.5 * (i + 1) / part_count);
  }
  std::uint32_t first = 0;
  for (std::uint32_t i = 0; i < part_count; ++i) {
    const ColoredVertices vertices = ColorVertices(job.GetPart(i, object));
    for (std::size_t corner = 0; corner < vertices.triangles.size(); corner += 3) {
      std::string& bytes = output.bytes();
      bytes.push_back(3);
      for (std::size_t j = 0; j < 3; ++j) {
        Append(bytes, first + vertices.triangles[corner + j]);
      }
    }
    first += static_cast<std::uint32_t>(vertices.size());
    job.ReportProgress(0.5 + 0.5 * (i + 1) / part_count);
  }
  output.Finish();
  if (part_count > 1) {
    job.AddWarning("PLY files have no separate objects, so everything became one.");
  }
}

MulciberStatus ExportFile(MulciberJob* job, MulciberString /*extension*/) {
  return mulciber_sdk::Guard(*host, job, Export);
}

constexpr MulciberExporter kExporter{.struct_size = sizeof(MulciberExporter),
                                     .export_file = ExportFile};

constexpr MulciberPlugin kPlugin{.struct_size = sizeof(MulciberPlugin),
                                 .interface_major = MULCIBER_INTERFACE_MAJOR,
                                 .interface_minor = MULCIBER_INTERFACE_MINOR,
                                 .importer = nullptr,
                                 .exporter = &kExporter,
                                 .tools = nullptr};

}  // namespace

const MulciberPlugin* mulciber_plugin_init(const MulciberHost* plugin_host) {
  host = plugin_host;
  return &kPlugin;
}
