#include "core/io/model_parser.h"

#include <expat.h>
#include <fast_float/fast_float.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <new>
#include <system_error>
#include <type_traits>
#include <utility>

namespace mulciber {
namespace {

// Expat puts the namespace, this character and the local name together.
constexpr char kSeparator = '|';

constexpr std::string_view kCore = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02";
constexpr std::string_view kMaterial =
    "http://schemas.microsoft.com/3dmanufacturing/material/2015/02";
constexpr std::string_view kProduction =
    "http://schemas.microsoft.com/3dmanufacturing/production/2015/06";
constexpr std::string_view kSecureContent =
    "http://schemas.microsoft.com/3dmanufacturing/securecontent/";

constexpr std::string_view kSpace = " \t\r\n";

std::string_view Trimmed(std::string_view text) {
  const std::size_t start = text.find_first_not_of(kSpace);
  return start == std::string_view::npos
             ? std::string_view()
             : text.substr(start, text.find_last_not_of(kSpace) - start + 1);
}

// Reads a number at the start of `text` and removes it.
template <typename Number>
bool TakeNumber(std::string_view& text, Number& value) {
  text.remove_prefix(std::min(text.find_first_not_of(kSpace), text.size()));
  const char* end = nullptr;
  if constexpr (std::is_floating_point_v<Number>) {
    // Doesn't depend on the system's language.
    const auto result = fast_float::from_chars(
        text.data(), text.data() + text.size(), value,
        fast_float::chars_format::general | fast_float::chars_format::allow_leading_plus);
    if (result.ec != std::errc() || !std::isfinite(value)) {
      return false;
    }
    end = result.ptr;
  } else {
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc()) {
      return false;
    }
    end = result.ptr;
  }
  text.remove_prefix(static_cast<std::size_t>(end - text.data()));
  return true;
}

template <typename Number>
bool ParseNumber(std::string_view text, Number& value) {
  return TakeNumber(text, value) && Trimmed(text).empty();
}

// Package part names in references start with a slash.
std::string PartName(std::string_view path) {
  return std::string(path.starts_with('/') ? path.substr(1) : path);
}

struct Name {
  explicit Name(std::string_view text) {
    const std::size_t separator = text.rfind(kSeparator);
    if (separator != std::string_view::npos) {
      space = text.substr(0, separator);
      text.remove_prefix(separator + 1);
    }
    local = text;
  }

  std::string_view space;
  std::string_view local;
};

}  // namespace

std::optional<Matrix4> ParseTransform(std::string_view text) {
  // 3MF writes the matrix for row vectors, one row after another, without the last column.
  Matrix4 result;
  for (std::size_t column = 0; column < 4; ++column) {
    for (std::size_t row = 0; row < 3; ++row) {
      if (!TakeNumber(text, result.at(row, column))) {
        return std::nullopt;
      }
    }
  }
  return Trimmed(text).empty() ? std::optional(result) : std::nullopt;
}

std::optional<Color> ParseColor(std::string_view text) {
  text = Trimmed(text);
  if ((text.size() != 7 && text.size() != 9) || text.front() != '#') {
    return std::nullopt;
  }
  std::array<std::uint8_t, 4> channels = {0, 0, 0, 255};
  for (std::size_t i = 0; 2 * i + 1 < text.size(); ++i) {
    const char* start = text.data() + 1 + 2 * i;
    const auto [end, error] = std::from_chars(start, start + 2, channels[i], 16);
    if (error != std::errc() || end != start + 2) {
      return std::nullopt;
    }
  }
  return Color{channels[0], channels[1], channels[2], channels[3]};
}

struct ModelParser::Impl {
  ModelPart part;
  XML_Parser parser = nullptr;
  std::optional<LoadError> error;

  std::map<std::string, std::string, std::less<>> namespaces;  // By prefix.
  std::uint32_t object_id = 0;
  ModelPart::Object* object = nullptr;    // Null outside an object.
  std::vector<Color>* colors = nullptr;   // Null outside a group of colors.
  std::string* metadata_value = nullptr;  // Null outside metadata.

  void Fail(LoadError::Kind kind, std::string detail = {}) {
    if (!error) {
      error = LoadError{kind, std::move(detail)};
    }
    XML_StopParser(parser, XML_FALSE);
  }

  // Exceptions must not pass through Expat, which is C.
  template <typename Function>
  static void Guard(void* data, Function function) {
    auto& self = *static_cast<Impl*>(data);
    // Expat may still report an event or two after it was stopped.
    if (self.error) {
      return;
    }
    try {
      function(self);
    } catch (const std::bad_alloc&) {
      self.Fail(LoadError::Kind::kOutOfMemory);
    }
  }

  void Start(const Name& element, const XML_Char** attributes);
  void StartModel(const XML_Char** attributes);
  void StartObject(const XML_Char** attributes);
  void AddVertex(const XML_Char** attributes);
  void AddTriangle(const XML_Char** attributes);
  void AddOtherAttribute(std::string_view name, std::string_view value);
  void AddReference(const XML_Char** attributes, bool is_item);
  void End(const Name& element);
};

// Calls `function` with the namespace and name, and with the value, of each attribute.
template <typename Function>
static void ForEachAttribute(const XML_Char** attributes, Function function) {
  for (; *attributes != nullptr; attributes += 2) {
    function(Name(attributes[0]), std::string_view(attributes[1]));
  }
}

void ModelParser::Impl::Start(const Name& element, const XML_Char** attributes) {
  if (element.space == kCore) {
    // The two that appear millions of times come first.
    if (element.local == "vertex") {
      AddVertex(attributes);
    } else if (element.local == "triangle") {
      AddTriangle(attributes);
    } else if (element.local == "model") {
      StartModel(attributes);
    } else if (element.local == "object") {
      StartObject(attributes);
    } else if (element.local == "component") {
      AddReference(attributes, false);
    } else if (element.local == "item") {
      AddReference(attributes, true);
    } else if (element.local == "metadata") {
      ForEachAttribute(attributes, [this](const Name& name, std::string_view value) {
        if (name.space.empty() && name.local == "name") {
          metadata_value = &part.metadata[std::string(value)];
          metadata_value->clear();
        }
      });
    }
  }
  const bool is_materials = element.space == kCore && element.local == "basematerials";
  if (is_materials || (element.space == kMaterial && element.local == "colorgroup")) {
    ForEachAttribute(attributes, [this](const Name& name, std::string_view value) {
      std::uint32_t id = 0;
      if (name.space.empty() && name.local == "id" && ParseNumber(value, id)) {
        colors = &part.colors[id];
      }
    });
  } else if (colors != nullptr && ((element.space == kCore && element.local == "base") ||
                                   (element.space == kMaterial && element.local == "color"))) {
    Color color{128, 128, 128, 255};
    ForEachAttribute(attributes, [&color](const Name& name, std::string_view value) {
      if (name.space.empty() && (name.local == "color" || name.local == "displaycolor")) {
        color = ParseColor(value).value_or(color);
      }
    });
    colors->push_back(color);
  }
}

void ModelParser::Impl::StartModel(const XML_Char** attributes) {
  constexpr std::array<std::pair<std::string_view, double>, 6> kUnits = {{{"micron", 0.001},
                                                                          {"millimeter", 1},
                                                                          {"centimeter", 10},
                                                                          {"inch", 25.4},
                                                                          {"foot", 304.8},
                                                                          {"meter", 1000}}};
  ForEachAttribute(attributes, [&](const Name& name, std::string_view value) {
    if (!name.space.empty()) {
      return;
    }
    if (name.local == "unit") {
      const auto unit =
          std::ranges::find(kUnits, value, &std::pair<std::string_view, double>::first) -
          kUnits.begin();
      if (unit == std::ssize(kUnits)) {
        Fail(LoadError::Kind::kDamaged);
      } else {
        part.unit_mm = kUnits.at(static_cast<std::size_t>(unit)).second;
      }
    } else if (name.local == "requiredextensions") {
      for (value = Trimmed(value); !value.empty(); value = Trimmed(value)) {
        const std::string_view prefix = value.substr(0, value.find_first_of(kSpace));
        value.remove_prefix(prefix.size());
        const auto found = namespaces.find(prefix);
        const std::string_view space =
            found != namespaces.end() ? std::string_view(found->second) : prefix;
        if (space.starts_with(kSecureContent)) {
          Fail(LoadError::Kind::kEncrypted);
        } else if (space != kProduction && space != kMaterial && space != kCore) {
          Fail(LoadError::Kind::kUnsupportedExtension, std::string(space));
        }
      }
    }
  });
}

void ModelParser::Impl::StartObject(const XML_Char** attributes) {
  ModelPart::Object new_object;
  std::optional<std::uint32_t> id;
  std::optional<std::uint32_t> group;
  std::uint32_t index = 0;
  ForEachAttribute(attributes, [&](const Name& name, std::string_view value) {
    std::uint32_t number = 0;
    if (!name.space.empty()) {
      return;
    }
    if (name.local == "name") {
      new_object.name = value;
    } else if (name.local == "id" && ParseNumber(value, number)) {
      id = number;
    } else if (name.local == "pid" && ParseNumber(value, number)) {
      group = number;
    } else if (name.local == "pindex" && ParseNumber(value, number)) {
      index = number;
    }
  });
  if (group) {
    new_object.color = {*group, index};
  }
  if (!id || part.objects.contains(*id)) {
    Fail(LoadError::Kind::kDamaged);
    return;
  }
  // Elements of a map stay where they are when others are added.
  object = &part.objects.emplace(*id, std::move(new_object)).first->second;
}

void ModelParser::Impl::AddVertex(const XML_Char** attributes) {
  Vec3f vertex;
  int found = 0;
  ForEachAttribute(attributes, [&](const Name& name, std::string_view value) {
    float* const coordinate = name.local == "x"   ? &vertex.x
                              : name.local == "y" ? &vertex.y
                              : name.local == "z" ? &vertex.z
                                                  : nullptr;
    if (coordinate != nullptr && name.space.empty() && ParseNumber(value, *coordinate)) {
      ++found;
    }
  });
  if (object == nullptr || found != 3) {
    Fail(LoadError::Kind::kDamaged);
    return;
  }
  object->vertices.push_back(vertex);
}

void ModelParser::Impl::AddTriangle(const XML_Char** attributes) {
  Triangle triangle{};
  int found = 0;
  std::string_view paint;
  std::optional<std::uint32_t> group;
  std::array<std::optional<std::uint32_t>, 3> color_indices;
  ForEachAttribute(attributes, [&](const Name& name, std::string_view value) {
    if (!name.space.empty()) {
      return;
    }
    std::uint32_t number = 0;
    if (name.local.size() == 2 && name.local[1] >= '1' && name.local[1] <= '3') {
      const auto corner = static_cast<std::size_t>(name.local[1] - '1');
      if (name.local[0] == 'v' && ParseNumber(value, triangle.at(corner))) {
        ++found;
      } else if (name.local[0] == 'p' && ParseNumber(value, number)) {
        color_indices.at(corner) = number;
      }
    } else if (name.local == "paint_color") {
      paint = value;
    } else if (name.local == "pid" && ParseNumber(value, number)) {
      group = number;
    } else if (!value.empty() && object != nullptr) {
      AddOtherAttribute(name.local, value);
    }
  });
  if (object == nullptr || found != 3) {
    Fail(LoadError::Kind::kDamaged);
    return;
  }
  // Mesh::Create refuses a mesh with more triangles than 32 bits can count.
  const auto index = static_cast<std::uint32_t>(object->triangles.size());
  if (!paint.empty()) {
    object->surface.painted.push_back(
        {index, static_cast<std::uint32_t>(paint.size()), object->surface.paint_text.size()});
    object->surface.paint_text += paint;
  }
  if (!group && object->color) {
    group = object->color->group;
  }
  if (const auto first = color_indices[0]; group && first) {
    object->triangle_colors.push_back(
        {index,
         *group,
         {*first, color_indices[1].value_or(*first), color_indices[2].value_or(*first)}});
  }
  object->triangles.push_back(triangle);
}

// Of the triangle that is being read.
void ModelParser::Impl::AddOtherAttribute(std::string_view name, std::string_view value) {
  constexpr std::size_t kMostNames = 16;
  TriangleAttributes& all = object->other_attributes;
  auto attribute = std::ranges::find(all, name, &TriangleAttribute::name);
  if (attribute == all.end()) {
    if (all.size() == kMostNames) {
      return;  // No program has this many.
    }
    all.push_back({std::string(name), {}, {}});
    attribute = all.end() - 1;
  }
  attribute->values.push_back({static_cast<std::uint32_t>(object->triangles.size()),
                               static_cast<std::uint32_t>(value.size()), attribute->text.size()});
  attribute->text += value;
}

void ModelParser::Impl::AddReference(const XML_Char** attributes, bool is_item) {
  ModelPart::Component reference;
  std::string printable;
  bool has_id = false;
  bool valid = true;
  ForEachAttribute(attributes, [&](const Name& name, std::string_view value) {
    if (name.space == kProduction && name.local == "path") {
      reference.path = PartName(value);
    } else if (name.space.empty() && name.local == "objectid") {
      has_id = ParseNumber(value, reference.object_id);
    } else if (name.space.empty() && name.local == "transform") {
      const std::optional<Matrix4> transform = ParseTransform(value);
      valid = transform.has_value();
      reference.transform = transform.value_or(Matrix4());
    } else if (name.space.empty() && name.local == "printable") {
      printable = value;
    }
  });
  if (!has_id || !valid || (!is_item && object == nullptr)) {
    Fail(LoadError::Kind::kDamaged);
  } else if (is_item) {
    part.items.push_back({std::move(reference.path), reference.object_id, reference.transform,
                          std::move(printable)});
  } else {
    object->components.push_back(std::move(reference));
  }
}

void ModelParser::Impl::End(const Name& element) {
  if (element.space == kCore && element.local == "object") {
    object = nullptr;
  } else if (element.space == kCore && element.local == "metadata") {
    metadata_value = nullptr;
  } else if (element.local == "basematerials" || element.local == "colorgroup") {
    colors = nullptr;
  }
}

ModelParser::ModelParser() : impl_(std::make_unique<Impl>()) {
  impl_->parser = XML_ParserCreateNS(nullptr, kSeparator);
  if (impl_->parser == nullptr) {
    throw std::bad_alloc();
  }
  XML_SetUserData(impl_->parser, impl_.get());
  XML_SetElementHandler(
      impl_->parser,
      [](void* data, const XML_Char* name, const XML_Char** attributes) {
        Impl::Guard(data, [&](Impl& self) { self.Start(Name(name), attributes); });
      },
      [](void* data, const XML_Char* name) {
        Impl::Guard(data, [&](Impl& self) { self.End(Name(name)); });
      });
  XML_SetCharacterDataHandler(impl_->parser, [](void* data, const XML_Char* text, int length) {
    Impl::Guard(data, [&](Impl& self) {
      if (self.metadata_value != nullptr) {
        self.metadata_value->append(text, static_cast<std::size_t>(length));
      }
    });
  });
  XML_SetStartNamespaceDeclHandler(
      impl_->parser, [](void* data, const XML_Char* prefix, const XML_Char* uri) {
        Impl::Guard(data, [&](Impl& self) {
          self.namespaces[prefix != nullptr ? prefix : ""] = uri != nullptr ? uri : "";
        });
      });
  XML_SetStartDoctypeDeclHandler(
      impl_->parser, [](void* data, const XML_Char*, const XML_Char*, const XML_Char*, int) {
        Impl::Guard(data, [](Impl& self) { self.Fail(LoadError::Kind::kDamaged); });
      });
}

ModelParser::~ModelParser() { XML_ParserFree(impl_->parser); }

bool ModelParser::Add(std::string_view piece) {
  if (impl_->error) {
    return false;
  }
  if (XML_Parse(impl_->parser, piece.data(), static_cast<int>(piece.size()), XML_FALSE) !=
      XML_STATUS_OK) {
    impl_->Fail(XML_GetErrorCode(impl_->parser) == XML_ERROR_NO_MEMORY
                    ? LoadError::Kind::kOutOfMemory
                    : LoadError::Kind::kDamaged);
    return false;
  }
  return true;
}

std::optional<LoadError> ModelParser::Finish() {
  if (!impl_->error && XML_Parse(impl_->parser, "", 0, XML_TRUE) != XML_STATUS_OK) {
    impl_->Fail(LoadError::Kind::kDamaged);
  }
  return impl_->error;
}

ModelPart& ModelParser::result() { return impl_->part; }

}  // namespace mulciber
