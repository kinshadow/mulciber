#ifndef MULCIBER_CORE_DOCUMENT_FILE_DATA_H_
#define MULCIBER_CORE_DOCUMENT_FILE_DATA_H_

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/document/surface_colors.h"
#include "core/geometry/mesh.h"

namespace mulciber {

// What a project file says about an object, a part or a copy that Mulciber doesn't use itself, so
// that saving can write it back. Nothing here changes after reading. Duplicates share it, so it
// also tells what something in the document was in the file. Only src/core/io/ looks inside.
//
// Texts are elements of the file as XML, or empty.

// An attribute of single triangles, such as paint_supports.
struct TriangleAttribute {
  std::string name;
  std::vector<SurfaceColors::Painted> values;  // In the order of the triangles.
  std::string text;                            // Of all values, one after the other.
};

using TriangleAttributes = std::vector<TriangleAttribute>;

struct PartFileData {
  // The rest is about these. If the part has another mesh now, some of it no longer fits.
  MeshPtr mesh;
  SurfaceColorsPtr surface;
  std::shared_ptr<const TriangleAttributes> attributes;  // Null if there are none.
  std::string settings;
  bool is_piece = false;  // It was only a piece of the part in the file. The rest fits.
};

struct ObjectFileData {
  std::vector<std::pair<MeshPtr, Matrix4>> shape;  // The mesh and place of each part.
  std::string settings;                            // Without the parts.
  std::vector<std::string> part_assembly;          // Where the assembly view puts parts.
  std::string layer_heights;
  std::string layer_ranges;
  std::string brim_ears;
  std::string cut;
};

struct InstanceFileData {
  std::string printable;    // The attribute, as it is.
  std::string plate_entry;  // Its element in the list of a plate.
  std::string assembly;     // Where the assembly view puts it.
};

// Every plate that was read or added has its own, so it also tells which one it is after others were
// removed.
struct PlateFileData {
  std::string settings;       // Without its copies, and without the names of files.
  std::string custom_layers;  // Pauses and other changes at some layers.
  // The place of the prime tower, as numbers of the project's print settings.
  std::string tower_x;
  std::string tower_y;
};

using PlateFileDataPtr = std::shared_ptr<const PlateFileData>;
using PartFileDataPtr = std::shared_ptr<const PartFileData>;
using ObjectFileDataPtr = std::shared_ptr<const ObjectFileData>;
using InstanceFileDataPtr = std::shared_ptr<const InstanceFileData>;

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_FILE_DATA_H_
