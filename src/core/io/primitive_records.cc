#include "core/io/primitive_records.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>

#include "core/document/plates.h"

namespace mulciber {
namespace {

// In the order of PrimitiveShape. They are in the users' files, so they must never change.
constexpr std::array<std::string_view, kPrimitiveShapeCount> kShapeNames = {
    "box",   "cylinder",        "cone",        "pyramid", "sphere",
    "wedge", "hexagonal_prism", "tetrahedron", "torus",   "tube"};

// The same holds for these.
constexpr std::array<std::pair<std::string_view, PartRole>, 4> kRoles = {
    {{"negative_part", PartRole::kNegative},
     {"modifier_part", PartRole::kModifier},
     {"support_blocker", PartRole::kSupportBlocker},
     {"support_enforcer", PartRole::kSupportEnforcer}}};

std::string_view NameOf(PartRole role) {
  for (const auto& [name, named_role] : kRoles) {
    if (named_role == role) {
      return name;
    }
  }
  return {};
}

std::optional<PartRole> RoleFor(std::string_view text) {
  for (const auto& [name, role] : kRoles) {
    if (name == text) {
      return role;
    }
  }
  return std::nullopt;
}

const nlohmann::json& Value(const nlohmann::json& object, const char* key) {
  static const nlohmann::json none;
  const auto found = object.find(key);
  return found != object.end() ? *found : none;
}

double NumberOr0(const nlohmann::json& value) {
  return value.is_number() ? value.get<double>() : 0;
}

// As in the 3MF format: the images of the axes, and then what is moved.
nlohmann::json ToNumbers(const Matrix4& transform) {
  nlohmann::json result = nlohmann::json::array();
  for (std::size_t column = 0; column < 4; ++column) {
    for (std::size_t row = 0; row < 3; ++row) {
      result.push_back(transform.at(row, column));
    }
  }
  return result;
}

std::optional<Matrix4> ToTransform(const nlohmann::json& numbers) {
  if (!numbers.is_array() || numbers.size() != 12) {
    return std::nullopt;
  }
  Matrix4 result;
  std::size_t i = 0;
  for (const nlohmann::json& number : numbers) {
    const double value = number.is_number() ? number.get<double>() : NAN;
    if (!std::isfinite(value)) {
      return std::nullopt;
    }
    result.at(i % 3, i / 3) = value;
    ++i;
  }
  return result.Inverse() ? std::optional(result) : std::nullopt;
}

std::optional<OtherPartRecord> ToOtherPart(const nlohmann::json& entry) {
  if (!entry.is_object()) {
    return std::nullopt;
  }
  const nlohmann::json& object = Value(entry, "object");
  const nlohmann::json& mesh_object = Value(entry, "mesh_object");
  const nlohmann::json& mesh = Value(entry, "mesh");
  const nlohmann::json& role = Value(entry, "role");
  const nlohmann::json& place = Value(entry, "place");
  const std::optional<Matrix4> transform = ToTransform(Value(entry, "transform"));
  if (!object.is_number_unsigned() || !mesh_object.is_number_unsigned() || !mesh.is_string() ||
      !role.is_string() || !place.is_number_unsigned() || !transform) {
    return std::nullopt;
  }
  const std::optional<PartRole> known_role = RoleFor(role.get_ref<const std::string&>());
  if (!known_role) {
    return std::nullopt;
  }
  return OtherPartRecord{object.get<std::uint32_t>(), mesh_object.get<std::uint32_t>(),
                         mesh.get<std::string>(),     *known_role,
                         place.get<std::size_t>(),    *transform};
}

std::optional<Bed> ToBed(const nlohmann::json& entry) {
  if (!entry.is_object()) {
    return std::nullopt;
  }
  const nlohmann::json& size = Value(entry, "size");
  if (!size.is_array() || size.size() != 3) {
    return std::nullopt;
  }
  Bed result{NumberOr0(size[0]), NumberOr0(size[1]), NumberOr0(size[2])};
  result.is_round = Value(entry, "round") == true;
  if (const nlohmann::json& areas = Value(entry, "blocked"); areas.is_array()) {
    for (const nlohmann::json& area : areas) {
      if (area.is_array() && area.size() == 4) {
        result.blocked.push_back({{NumberOr0(area[0]), NumberOr0(area[1]), 0},
                                  {NumberOr0(area[2]), NumberOr0(area[3]), 0}});
      }
    }
  }
  return IsUsable(result) ? std::optional(std::move(result)) : std::nullopt;
}

PrimitiveRecords ToPrimitives(const nlohmann::json& list) {
  PrimitiveRecords result;
  if (!list.is_array()) {
    return result;
  }
  for (const nlohmann::json& entry : list) {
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

std::string ToJson(const OwnData& data) {
  nlohmann::json list = nlohmann::json::array();
  for (const auto& [object, record] : data.primitives) {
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
  nlohmann::json root = {{"version", 1}, {"primitives", std::move(list)}};
  if (!data.other_parts.empty()) {
    nlohmann::json& others = root["other_parts"];
    for (const OtherPartRecord& record : data.other_parts) {
      others.push_back({{"object", record.object},
                        {"mesh_object", record.mesh_object},
                        {"mesh", record.mesh_hash},
                        {"role", NameOf(record.role)},
                        {"place", record.place},
                        {"transform", ToNumbers(record.transform)}});
    }
  }
  if (data.HasPlates()) {
    for (const Plate& plate : data.plates) {
      root["plates"].push_back({{"name", plate.name}});
    }
  }
  if (data.bed != Bed{}) {
    nlohmann::json& bed = root["bed"];
    bed = {{"size", {data.bed.width_mm, data.bed.depth_mm, data.bed.height_mm}}};
    if (data.bed.is_round) {
      bed["round"] = true;
    }
    for (const Bounds& area : data.bed.blocked) {
      bed["blocked"].push_back({area.minimum.x, area.minimum.y, area.maximum.x, area.maximum.y});
    }
  }
  return root.dump(1) + "\n";
}

OwnData ParseOwnData(std::string_view json) {
  OwnData result;
  const nlohmann::json root = nlohmann::json::parse(json, nullptr, false);
  if (!root.is_object() || Value(root, "version") != 1) {
    return result;
  }
  result.primitives = ToPrimitives(Value(root, "primitives"));
  if (const nlohmann::json& others = Value(root, "other_parts"); others.is_array()) {
    for (const nlohmann::json& entry : others) {
      if (auto record = ToOtherPart(entry)) {
        result.other_parts.push_back(*std::move(record));
      }
    }
  }
  if (const nlohmann::json& plates = Value(root, "plates"); plates.is_array() && !plates.empty()) {
    result.plates.clear();
    for (const nlohmann::json& entry : plates) {
      if (result.plates.size() < kMostPlates) {
        const auto name = entry.is_object() ? Value(entry, "name") : nlohmann::json();
        result.plates.push_back({name.is_string() ? name.get<std::string>() : std::string(),
                                 std::make_shared<const PlateFileData>()});
      }
    }
  }
  if (const auto bed = ToBed(Value(root, "bed"))) {
    result.bed = *bed;
  }
  return result;
}

}  // namespace mulciber
