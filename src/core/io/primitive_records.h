#ifndef MULCIBER_CORE_IO_PRIMITIVE_RECORDS_H_
#define MULCIBER_CORE_IO_PRIMITIVE_RECORDS_H_

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

#include "core/geometry/primitives.h"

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

// Differs if another program changed the mesh, except by rare chance. Not meant to stop anyone from
// faking it. The same on every platform.
[[nodiscard]] std::string HashOf(const Mesh& mesh);

[[nodiscard]] std::string ToJson(const PrimitiveRecords& records);

// Leaves out everything that isn't understood or valid.
[[nodiscard]] PrimitiveRecords ParsePrimitiveRecords(std::string_view json);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_PRIMITIVE_RECORDS_H_
