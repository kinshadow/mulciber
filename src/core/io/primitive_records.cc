#include "core/io/primitive_records.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>

#include "core/document/palette.h"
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

// In the order of TextUse and TextAlign.
constexpr std::array<std::string_view, 4> kTextUses = {"lying", "standing", "raised", "cut"};
constexpr std::array<std::string_view, 3> kTextAligns = {"left", "middle", "right"};
// In the order of FlatShape::Kind and OutlineUse.
constexpr std::array<std::string_view, 3> kOutlineKinds = {"rectangle", "circle", "path"};
constexpr std::array<std::string_view, 3> kOutlineUses = {"raise", "cut", "turn"};

// In the order of Dimension::Kind.
constexpr std::array<std::string_view, 3> kDimensionKinds = {"distance", "planes", "diameter"};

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

nlohmann::json ToNumbers(const OutlinePoint& point) { return {point.x, point.y}; }

// A loop is a list with its start, and then two numbers for each straight step and six for each
// curve.
nlohmann::json ToLoop(const OutlineLoop& loop) {
  nlohmann::json result = nlohmann::json::array({ToNumbers(loop.start)});
  for (const OutlineStep& step : loop.steps) {
    if (step.is_curve) {
      result.push_back({step.first_control.x, step.first_control.y, step.second_control.x,
                        step.second_control.y, step.end.x, step.end.y});
    } else {
      result.push_back(ToNumbers(step.end));
    }
  }
  return result;
}

nlohmann::json ToEntry(std::uint32_t object, const TextRecord& record) {
  const TextShape& text = *record.text;
  nlohmann::json glyphs = nlohmann::json::array();
  for (const Glyph& glyph : text.glyphs) {
    nlohmann::json loops = nlohmann::json::array();
    for (const OutlineLoop& loop : glyph) {
      loops.push_back(ToLoop(loop));
    }
    glyphs.push_back(std::move(loops));
  }
  nlohmann::json lines = nlohmann::json::array();
  for (const TextLine& line : text.lines) {
    nlohmann::json places = nlohmann::json::array();
    for (const PlacedGlyph& placed : line.glyphs) {
      places.push_back({placed.glyph, placed.letter, placed.place.x, placed.place.y});
    }
    lines.push_back(
        {{"glyphs", std::move(places)}, {"letters", line.letters}, {"width", line.width}});
  }
  return {{"object", object},
          {"mesh", record.mesh_hash},
          {"text", text.text},
          {"font", text.font},
          {"bold", text.is_bold},
          {"italic", text.is_italic},
          {"use", kTextUses.at(static_cast<std::size_t>(text.use))},
          {"align", kTextAligns.at(static_cast<std::size_t>(text.align))},
          {"height", text.height_mm},
          {"depth", text.depth_mm},
          {"letter_gap", text.letter_gap},
          {"line_distance", text.line_distance},
          {"line_height", text.line_height},
          {"glyphs", std::move(glyphs)},
          {"lines", std::move(lines)}};
}

// Not a number if there isn't one, so that IsValid() refuses it.
double NumberAt(const nlohmann::json& list, std::size_t place) {
  return list.is_array() && place < list.size() && list[place].is_number()
             ? list[place].get<double>()
             : NAN;
}

OutlinePoint PointAt(const nlohmann::json& list, std::size_t place) {
  return {NumberAt(list, place), NumberAt(list, place + 1)};
}

OutlineLoop ParseLoop(const nlohmann::json& list) {
  OutlineLoop result;
  bool is_first = true;
  for (const nlohmann::json& entry : list) {
    if (is_first) {
      result.start = PointAt(entry, 0);
      is_first = false;
    } else if (entry.size() > 2) {
      result.steps.push_back({true, PointAt(entry, 0), PointAt(entry, 2), PointAt(entry, 4)});
    } else {
      result.steps.push_back({.end = PointAt(entry, 0)});
    }
  }
  return result;
}

std::uint32_t CountOr0(const nlohmann::json& value) {
  constexpr std::uint64_t kMost = 1000000;
  return value.is_number_unsigned() && value.get<std::uint64_t>() <= kMost
             ? value.get<std::uint32_t>()
             : 0;
}

template <std::size_t kCount>
std::optional<std::size_t> PlaceIn(const std::array<std::string_view, kCount>& names,
                                   const nlohmann::json& value) {
  for (std::size_t i = 0; i < kCount; ++i) {
    if (value.is_string() && value.get_ref<const std::string&>() == names.at(i)) {
      return i;
    }
  }
  return std::nullopt;
}

std::shared_ptr<const TextShape> ParseText(const nlohmann::json& entry) {
  const nlohmann::json& text = Value(entry, "text");
  const nlohmann::json& font = Value(entry, "font");
  const auto use = PlaceIn(kTextUses, Value(entry, "use"));
  const auto align = PlaceIn(kTextAligns, Value(entry, "align"));
  const nlohmann::json& glyphs = Value(entry, "glyphs");
  const nlohmann::json& lines = Value(entry, "lines");
  if (!text.is_string() || !font.is_string() || !use || !align || !glyphs.is_array() ||
      !lines.is_array()) {
    return nullptr;
  }
  TextShape result{.text = text.get<std::string>(),
                   .font = font.get<std::string>(),
                   .is_bold = Value(entry, "bold") == true,
                   .is_italic = Value(entry, "italic") == true,
                   .use = static_cast<TextUse>(*use),
                   .align = static_cast<TextAlign>(*align),
                   .height_mm = NumberOr0(Value(entry, "height")),
                   .depth_mm = NumberOr0(Value(entry, "depth")),
                   .letter_gap = NumberOr0(Value(entry, "letter_gap")),
                   .line_distance = NumberOr0(Value(entry, "line_distance")),
                   .line_height = NumberOr0(Value(entry, "line_height"))};
  for (const nlohmann::json& loops : glyphs) {
    Glyph& glyph = result.glyphs.emplace_back();
    for (const nlohmann::json& loop : loops) {
      glyph.push_back(ParseLoop(loop));
    }
  }
  for (const nlohmann::json& line : lines) {
    if (!line.is_object()) {
      return nullptr;
    }
    TextLine& to = result.lines.emplace_back();
    to.letters = CountOr0(Value(line, "letters"));
    to.width = NumberOr0(Value(line, "width"));
    for (const nlohmann::json& placed : Value(line, "glyphs")) {
      if (!placed.is_array() || placed.size() != 4) {
        return nullptr;
      }
      to.glyphs.push_back({CountOr0(placed[0]), CountOr0(placed[1]), PointAt(placed, 2)});
    }
  }
  return IsValid(result) ? std::make_shared<const TextShape>(std::move(result)) : nullptr;
}

TextRecords ToTexts(const nlohmann::json& list) {
  TextRecords result;
  if (!list.is_array()) {
    return result;
  }
  for (const nlohmann::json& entry : list) {
    if (!entry.is_object()) {
      continue;
    }
    const nlohmann::json& object = Value(entry, "object");
    const nlohmann::json& mesh = Value(entry, "mesh");
    if (object.is_number_unsigned() && mesh.is_string()) {
      if (auto text = ParseText(entry)) {
        result[object.get<std::uint32_t>()] = {mesh.get<std::string>(), std::move(text)};
      }
    }
  }
  return result;
}

// A path is its start, and then three numbers for each step: its end and its bulge.
nlohmann::json ToEntry(const FlatShape& shape) {
  nlohmann::json result = {{"kind", kOutlineKinds.at(static_cast<std::size_t>(shape.kind))},
                           {"place", {shape.place.x, shape.place.y}}};
  if (shape.kind == FlatShape::Kind::kPath) {
    nlohmann::json& steps = result["steps"];
    steps = nlohmann::json::array();
    for (const FlatStep& step : shape.steps) {
      steps.push_back({step.end.x, step.end.y, step.bulge});
    }
  } else {
    result["width"] = shape.width;
  }
  if (shape.kind == FlatShape::Kind::kRectangle) {
    result["height"] = shape.height;
    result["corner"] = shape.corner;
  }
  if (shape.is_hole) {
    result["hole"] = true;
  }
  return result;
}

nlohmann::json ToEntry(std::uint32_t object, const OutlineRecord& record) {
  const FlatOutline& outline = *record.outline;
  nlohmann::json shapes = nlohmann::json::array();
  for (const FlatShape& shape : outline.shapes) {
    shapes.push_back(ToEntry(shape));
  }
  return {{"object", object},
          {"mesh", record.mesh_hash},
          {"use", kOutlineUses.at(static_cast<std::size_t>(outline.use))},
          {"depth", outline.depth_mm},
          {"on_face", outline.is_on_face},
          {"turn", outline.turn_degrees},
          {"axis_level", outline.is_axis_level},
          {"axis", outline.axis_mm},
          {"shapes", std::move(shapes)}};
}

std::shared_ptr<const FlatOutline> ParseOutline(const nlohmann::json& entry) {
  const auto use = PlaceIn(kOutlineUses, Value(entry, "use"));
  const nlohmann::json& shapes = Value(entry, "shapes");
  if (!use || !shapes.is_array()) {
    return nullptr;
  }
  FlatOutline result{.shapes = {},
                     .use = static_cast<OutlineUse>(*use),
                     .depth_mm = NumberOr0(Value(entry, "depth")),
                     .is_on_face = Value(entry, "on_face") == true,
                     .turn_degrees = NumberOr0(Value(entry, "turn")),
                     .is_axis_level = Value(entry, "axis_level") == true,
                     .axis_mm = NumberOr0(Value(entry, "axis"))};
  for (const nlohmann::json& from : shapes) {
    const auto kind = from.is_object() ? PlaceIn(kOutlineKinds, Value(from, "kind")) : std::nullopt;
    if (!kind) {
      return nullptr;
    }
    FlatShape& shape = result.shapes.emplace_back();
    shape.kind = static_cast<FlatShape::Kind>(*kind);
    const nlohmann::json& place = Value(from, "place");
    shape.place = {NumberAt(place, 0), NumberAt(place, 1)};
    shape.width = NumberOr0(Value(from, "width"));
    shape.height = NumberOr0(Value(from, "height"));
    shape.corner = NumberOr0(Value(from, "corner"));
    shape.is_hole = Value(from, "hole") == true;
    if (const nlohmann::json& steps = Value(from, "steps"); steps.is_array()) {
      shape.steps.reserve(steps.size());
      for (const nlohmann::json& step : steps) {
        shape.steps.push_back({{NumberAt(step, 0), NumberAt(step, 1)}, NumberAt(step, 2)});
      }
    }
  }
  return IsValid(result) ? std::make_shared<const FlatOutline>(std::move(result)) : nullptr;
}

OutlineRecords ToOutlines(const nlohmann::json& list) {
  OutlineRecords result;
  if (!list.is_array()) {
    return result;
  }
  for (const nlohmann::json& entry : list) {
    if (!entry.is_object()) {
      continue;
    }
    const nlohmann::json& object = Value(entry, "object");
    const nlohmann::json& mesh = Value(entry, "mesh");
    if (object.is_number_unsigned() && mesh.is_string()) {
      if (auto outline = ParseOutline(entry)) {
        result[object.get<std::uint32_t>()] = {mesh.get<std::string>(), std::move(outline)};
      }
    }
  }
  return result;
}

nlohmann::json ToEntry(const DimensionRecord& record) {
  nlohmann::json ends = nlohmann::json::array();
  for (std::size_t i = 0; i < record.objects.size(); ++i) {
    const DimensionEnd& end = record.dimension.ends.at(i);
    nlohmann::json entry = {{"object", record.objects.at(i)},
                            {"copy", end.copy.index},
                            {"place", {end.place.x, end.place.y, end.place.z}},
                            {"on_surface", {end.on_surface.x, end.on_surface.y, end.on_surface.z}}};
    if (end.outward != Vec3d{}) {
      entry["outward"] = {end.outward.x, end.outward.y, end.outward.z};
    }
    ends.push_back(std::move(entry));
  }
  return {{"kind", kDimensionKinds.at(static_cast<std::size_t>(record.dimension.kind))},
          {"ends", std::move(ends)}};
}

std::optional<DimensionRecord> ToDimension(const nlohmann::json& entry) {
  if (!entry.is_object()) {
    return std::nullopt;
  }
  const auto kind = PlaceIn(kDimensionKinds, Value(entry, "kind"));
  const nlohmann::json& ends = Value(entry, "ends");
  DimensionRecord result;
  if (!kind || !ends.is_array() || ends.size() != result.objects.size()) {
    return std::nullopt;
  }
  result.dimension.kind = static_cast<Dimension::Kind>(*kind);
  for (std::size_t i = 0; i < result.objects.size(); ++i) {
    const nlohmann::json& from = ends[i];
    if (!from.is_object()) {
      return std::nullopt;
    }
    const nlohmann::json& object = Value(from, "object");
    const nlohmann::json& copy = Value(from, "copy");
    if (!object.is_number_unsigned() || !copy.is_number_unsigned()) {
      return std::nullopt;
    }
    const auto vector = [&from](const char* key) {
      const nlohmann::json& numbers = Value(from, key);
      return Vec3d{NumberAt(numbers, 0), NumberAt(numbers, 1), NumberAt(numbers, 2)};
    };
    result.objects.at(i) = object.get<std::uint32_t>();
    DimensionEnd& end = result.dimension.ends.at(i);
    end.copy.index = copy.get<std::size_t>();
    end.place = vector("place");
    end.on_surface = vector("on_surface");
    end.outward = vector("outward");
  }
  return result;
}

std::vector<DimensionRecord> ToDimensions(const nlohmann::json& list) {
  constexpr std::size_t kMost = 10000;  // So that a faulty file can't take all memory.
  std::vector<DimensionRecord> result;
  if (!list.is_array()) {
    return result;
  }
  for (const nlohmann::json& entry : list) {
    auto record = ToDimension(entry);
    if (record && result.size() < kMost) {
      result.push_back(*record);
    }
  }
  return result;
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

std::vector<Color> ToPalette(const nlohmann::json& list) {
  std::vector<Color> result;
  if (!list.is_array() || list.size() > kMostPaletteColors) {
    return result;
  }
  for (const nlohmann::json& entry : list) {
    std::array<std::uint8_t, 3> channels{};
    // Leaving one out would change the numbers of the others.
    if (!entry.is_array() || entry.size() != channels.size()) {
      return {};
    }
    for (std::size_t i = 0; i < channels.size(); ++i) {
      if (!entry[i].is_number_unsigned() || entry[i].get<unsigned>() > 255) {
        return {};
      }
      channels.at(i) = entry[i].get<std::uint8_t>();
    }
    result.push_back({channels[0], channels[1], channels[2], 255});
  }
  return result;
}

std::vector<DimensionRecord> DimensionRecordsOf(
    const Scene& scene, const std::function<std::uint32_t(std::size_t)>& number_of) {
  std::vector<DimensionRecord> result;
  for (const Dimension& dimension : scene.dimensions) {
    DimensionRecord record{dimension, {}};
    bool is_complete = true;
    for (std::size_t i = 0; i < record.objects.size(); ++i) {
      DimensionEnd& end = record.dimension.ends.at(i);
      const auto object = std::ranges::find(scene.objects, end.copy.object, &Object::id);
      is_complete = is_complete && object != scene.objects.end();
      if (is_complete) {
        record.objects.at(i) = number_of(static_cast<std::size_t>(object - scene.objects.begin()));
        end.copy.object = {};
      }
    }
    if (is_complete) {
      result.push_back(record);
    }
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
  for (const auto& [object, record] : data.texts) {
    root["texts"].push_back(ToEntry(object, record));
  }
  for (const auto& [object, record] : data.outlines) {
    root["outlines"].push_back(ToEntry(object, record));
  }
  for (const DimensionRecord& record : data.dimensions) {
    root["dimensions"].push_back(ToEntry(record));
  }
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
  for (const Color& color : data.palette) {
    root["palette"].push_back({color.red, color.green, color.blue});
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
  result.texts = ToTexts(Value(root, "texts"));
  result.outlines = ToOutlines(Value(root, "outlines"));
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
  result.dimensions = ToDimensions(Value(root, "dimensions"));
  result.palette = ToPalette(Value(root, "palette"));
  return result;
}

}  // namespace mulciber
