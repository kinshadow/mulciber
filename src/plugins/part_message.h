#ifndef MULCIBER_PLUGINS_PART_MESSAGE_H_
#define MULCIBER_PLUGINS_PART_MESSAGE_H_

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/document/document.h"
#include "plugins/worker_process.h"
#include "plugins/worker_protocol.h"

namespace mulciber {

// Parts on their way to a worker, and back.

// Throws if something that a plugin sent can't be right.
void ExpectFromPlugin(bool condition);

// True if `matrix` turns a mesh inside out, unless the order of its corners changes too.
[[nodiscard]] bool Mirrors(const Matrix4& matrix);

// Where the vertices are after `matrix`. Throws a PluginFailure if one is endlessly far away.
[[nodiscard]] std::vector<Vec3f> MovedVertices(const Mesh& mesh, const Matrix4& matrix);

// Sends a part as it is in the world. What counts, and what is known about the mesh, is filled in
// here. Returns false if the colors are only about right.
bool SendPart(WorkerProcess& worker, const Part& part, const Matrix4& to_world,
              std::span<const Color> filaments, PartHeader header);

// Checked as far as that is possible without knowing what it is for. Its triangles can still name
// vertices that don't exist.
struct PartMessage {
  PartHeader header;
  std::string name;
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  std::vector<std::array<Color, 3>> corner_colors;  // One for each triangle, or none.
  std::vector<std::uint32_t> filaments;             // The same, counted from 1.
};
[[nodiscard]] PartMessage ReadPartMessage(WorkerProcess& worker, std::uint64_t length);

// Nothing for triangles whose colors can't be seen. Null if that is so for all.
[[nodiscard]] SurfaceColorsPtr SurfaceWith(std::span<const std::array<Color, 3>> corner_colors);

// The contents of a kCopy message.
struct CopyMessage {
  std::uint64_t object = 0;
  Matrix4 transform;
};
[[nodiscard]] CopyMessage ReadCopyMessage(WorkerProcess& worker, std::uint64_t length);

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_PART_MESSAGE_H_
