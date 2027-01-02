#ifndef MULCIBER_CORE_IO_PRIMITIVE_RECORDS_H_
#define MULCIBER_CORE_IO_PRIMITIVE_RECORDS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/flat_outline.h"
#include "core/geometry/primitives.h"
#include "core/geometry/text_shape.h"

namespace mulciber {

// The package part with what Mulciber adds to a 3MF file, and its place in _rels/.rels.
inline constexpr std::string_view kOwnDataName = "Metadata/mulciber.json";
inline constexpr std::string_view kOwnDataRelationship =
    "https://kinshadow.github.io/mulciber/2026/data";

// The settings of a primitive, and which mesh they gave.
struct PrimitiveRecord {
  std::string mesh_hash;
  Primitive primitive;

  friend bool operator==(const PrimitiveRecord&, const PrimitiveRecord&) = default;
};

// By the number of the object in the 3MF file that has the mesh.
using PrimitiveRecords = std::map<std::uint32_t, PrimitiveRecord>;

struct TextRecord {
  std::string mesh_hash;
  std::shared_ptr<const TextShape> text;  // Never null.

  friend bool operator==(const TextRecord& a, const TextRecord& b) {
    return a.mesh_hash == b.mesh_hash && *a.text == *b.text;
  }
};

using TextRecords = std::map<std::uint32_t, TextRecord>;

struct OutlineRecord {
  std::string mesh_hash;
  std::shared_ptr<const FlatOutline> outline;  // Never null.

  friend bool operator==(const OutlineRecord& a, const OutlineRecord& b) {
    return a.mesh_hash == b.mesh_hash && *a.outline == *b.outline;
  }
};

using OutlineRecords = std::map<std::uint32_t, OutlineRecord>;

// A part that isn't printed, such as a hole. Its mesh is in the file, but nothing there uses it, so
// that other programs don't print it.
struct OtherPartRecord {
  std::uint32_t object = 0;  // What it is a part of.
  std::uint32_t mesh_object = 0;
  std::string mesh_hash;
  PartRole role = PartRole::kNegative;
  std::size_t place = 0;  // Among all parts of its object.
  Matrix4 transform;

  friend bool operator==(const OtherPartRecord&, const OtherPartRecord&) = default;
};

// A dimension whose ends are in objects of the file.
struct DimensionRecord {
  Dimension dimension;  // The objects in it mean nothing, but the numbers of the copies do.
  std::array<std::uint32_t, 2> objects = {};

  friend bool operator==(const DimensionRecord&, const DimensionRecord&) = default;
};
// `number_of` is the number in the file of an object in the scene, by its place there.
[[nodiscard]] std::vector<DimensionRecord> DimensionRecordsOf(
    const Scene& scene, const std::function<std::uint32_t(std::size_t)>& number_of);

struct OwnData {
  PrimitiveRecords primitives = {};
  std::vector<OtherPartRecord> other_parts = {};  // By object, and then by place.
  // Of a file that isn't a Bambu project.
  std::vector<Plate> plates = {{}};
  Bed bed = {};
  TextRecords texts = {};
  OutlineRecords outlines = {};
  std::vector<DimensionRecord> dimensions = {};
  std::vector<Color> palette = {};  // Of a file without filaments. See palette.h.

  // More than one, or a name.
  bool HasPlates() const { return plates.size() != 1 || !plates.front().name.empty(); }
  // Whether there is nothing worth keeping.
  bool empty() const {
    return primitives.empty() && texts.empty() && outlines.empty() && other_parts.empty() &&
           !HasPlates() && bed == Bed{} && palette.empty() && dimensions.empty();
  }
  friend bool operator==(const OwnData&, const OwnData&) = default;
};

// Differs if another program changed the mesh, except by rare chance. Not meant to stop anyone from
// faking it. The same on every platform.
[[nodiscard]] std::string HashOf(const Mesh& mesh);

[[nodiscard]] std::string ToJson(const OwnData& data);

// Leaves out everything that isn't understood or valid.
[[nodiscard]] OwnData ParseOwnData(std::string_view json);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_PRIMITIVE_RECORDS_H_
