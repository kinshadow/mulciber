#include "core/io/primitive_records.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <utility>

namespace mulciber {
namespace {

// In the order of PrimitiveShape. They are in the users' files, so they must never change.
constexpr std::array<std::string_view, kPrimitiveShapeCount> kShapeNames = {
    "box",   "cylinder",        "cone",        "pyramid", "sphere",
    "wedge", "hexagonal_prism", "tetrahedron", "torus",   "tube"};

const nlohmann::json& Value(const nlohmann::json& object, const char* key) {
  static const nlohmann::json none;
  const auto found = object.find(key);
  return found != object.end() ? *found : none;
}

double NumberOr0(const nlohmann::json& value) {
  return value.is_number() ? value.get<double>() : 0;
}

}  // namespace

std::string HashOf(const Mesh& mesh) {
  // FNV-1a, one 32-bit number at a time.
  std::uint64_t hash = 0xcbf29ce484222325;
  const auto add = [&hash](std::uint32_t value) { hash = (hash ^ value) * 0x100000001b3; };
  for (const Vec3f& vertex : mesh.vertices()) {
    for (const float value : {vertex.x, vertex.y, vertex.z}) {
      add(std::bit_cast<std::uint32_t>(value + 0.0F));  // Without a negative 0.
    }
  }
  for (const Triangle& triangle : mesh.triangles()) {
    std::ranges::for_each(triangle, add);
  }
  constexpr std::string_view kDigits = "0123456789abcdef";
  std::string result;
  for (int shift = 60; shift >= 0; shift -= 4) {
    result += kDigits[(hash >> static_cast<unsigned>(shift)) & 0xfU];
  }
  return result;
}

std::string ToJson(const PrimitiveRecords& records) {
  nlohmann::json list = nlohmann::json::array();
  for (const auto& [object, record] : records) {
    const Primitive& primitive = record.primitive;
    nlohmann::json entry = {{"object", object},
                            {"mesh", record.mesh_hash},
                            {"shape", kShapeNames.at(static_cast<std::size_t>(primitive.shape))},
                            {"size", {primitive.size.x, primitive.size.y, primitive.size.z}}};
    if (primitive.wall > 0) {
      entry["wall"] = primitive.wall;
    }
    if (primitive.sides > 0) {
      entry["sides"] = primitive.sides;
    }
    list.push_back(std::move(entry));
  }
  return nlohmann::json{{"version", 1}, {"primitives", std::move(list)}}.dump(1) + "\n";
}

PrimitiveRecords ParsePrimitiveRecords(std::string_view json) {
  PrimitiveRecords result;
  const nlohmann::json root = nlohmann::json::parse(json, nullptr, false);
  if (!root.is_object() || Value(root, "version") != 1 || !Value(root, "primitives").is_array()) {
    return result;
  }
  for (const nlohmann::json& entry : Value(root, "primitives")) {
    if (!entry.is_object()) {
      continue;
    }
    const nlohmann::json& object = Value(entry, "object");
    const nlohmann::json& mesh = Value(entry, "mesh");
    const nlohmann::json& shape = Value(entry, "shape");
    const nlohmann::json& size = Value(entry, "size");
    if (!object.is_number_unsigned() || !mesh.is_string() || !shape.is_string() ||
        !size.is_array() || size.size() != 3) {
      continue;
    }
    const auto name = static_cast<std::size_t>(
        std::ranges::find(kShapeNames, std::string_view(shape.get_ref<const std::string&>())) -
        kShapeNames.begin());
    const double sides = NumberOr0(Value(entry, "sides"));
    if (name == kShapeNames.size() || !(sides >= 0 && sides <= 1000)) {
      continue;
    }
    const Primitive primitive{static_cast<PrimitiveShape>(name),
                              {NumberOr0(size[0]), NumberOr0(size[1]), NumberOr0(size[2])},
                              NumberOr0(Value(entry, "wall")),
                              static_cast<int>(sides)};
    if (IsValid(primitive)) {
      result[object.get<std::uint32_t>()] = {mesh.get<std::string>(), primitive};
    }
  }
  return result;
}

}  // namespace mulciber
