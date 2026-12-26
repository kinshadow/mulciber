#ifndef MULCIBER_CORE_IO_MODEL_TEXT_H_
#define MULCIBER_CORE_IO_MODEL_TEXT_H_

#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>

#include "core/document/document.h"

namespace mulciber {

// How a 3D model part of a 3MF file writes things.

// For the value of an attribute.
std::string EscapedXml(std::string_view text);

// The 12 numbers that ParseTransform() reads back as the same matrix.
std::string TransformText(const Matrix4& transform);

// True if WriteMeshObject() needs a number for a group of colors.
bool HasOwnColors(const Part& part);

struct MeshObject {
  std::uint32_t id = 0;
  std::uint32_t color_group = 0;  // Its number.
  // More of the object's attributes, starting with a space, or empty.
  std::string attributes;
  // The size of the file's unit.
  double unit_mm = 1;
};

// Writes the mesh of `part` with its colors and painting, but not its name, as an <object>.
// If the part has colors, a group of them comes before it. `out` must have the classic locale.
void WriteMeshObject(std::ostream& out, const MeshObject& object, const Part& part);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_MODEL_TEXT_H_
