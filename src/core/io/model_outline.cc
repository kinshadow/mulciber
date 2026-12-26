#include "core/io/model_outline.h"

#include <expat.h>

#include <algorithm>
#include <charconv>
#include <memory>
#include <new>
#include <type_traits>

namespace mulciber {
namespace {

constexpr std::string_view kCore = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02|";
constexpr std::string_view kSpace = " \t\r\n";

struct Outliner {
  explicit Outliner(XML_Parser expat) : parser(expat) {}

  XML_Parser parser;
  ModelOutline result;
  std::vector<TextElement*> open;  // Null for elements that aren't asked for.
  std::vector<std::string> names;  // Of the open elements, without their namespace.
  bool failed = false;

  std::size_t Position() const {
    return static_cast<std::size_t>(XML_GetCurrentByteIndex64(parser));
  }
  std::size_t PositionAfter() const {
    return Position() + static_cast<std::size_t>(XML_GetCurrentByteCount64(parser));
  }
  bool IsIn(std::string_view parent) const { return !names.empty() && names.back() == parent; }

  // The place for an element with this name inside the ones that are open, or null.
  TextElement* PlaceFor(std::string_view name, const XML_Char** attributes) {
    if (names.empty()) {
      return name == "model" ? &result.model : nullptr;
    }
    if (names.size() == 1) {
      return name == "resources" ? &result.resources : name == "build" ? &result.build : nullptr;
    }
    if (names.size() == 2 && IsIn("build")) {
      return name == "item" ? &result.items.emplace_back() : nullptr;
    }
    if (names.size() == 2 && IsIn("resources")) {
      ModelOutline::Resource& resource = result.resource_list.emplace_back();
      resource.is_object = name == "object";
      for (; *attributes != nullptr; attributes += 2) {
        const std::string_view value = attributes[1];
        if (std::string_view(attributes[0]) == "id") {
          std::from_chars(value.data(), value.data() + value.size(), resource.id);
        }
      }
      return &resource;
    }
    if (names.size() == 3 && IsIn("object") && name == "components") {
      return &result.resource_list.back().components.emplace();
    }
    return nullptr;
  }

  void Start(std::string_view name, const XML_Char** attributes) {
    if (name.starts_with(kCore)) {
      name.remove_prefix(kCore.size());
    }
    TextElement* const element = PlaceFor(name, attributes);
    if (element != nullptr) {
      element->start = Position();
      element->content_start = PositionAfter();
    }
    // An element inside a list moves when the list grows, but by then it isn't open anymore.
    open.push_back(element);
    names.emplace_back(name);
  }

  void End() {
    if (TextElement* const element = open.back()) {
      element->content_end = Position();
      element->end = PositionAfter();
    }
    open.pop_back();
    names.pop_back();
  }

  // Exceptions must not pass through Expat, which is C.
  template <typename Function>
  static void Guard(void* data, Function function) {
    auto& self = *static_cast<Outliner*>(data);
    if (self.failed) {
      return;
    }
    try {
      function(self);
    } catch (const std::bad_alloc&) {
      self.failed = true;
      XML_StopParser(self.parser, XML_FALSE);
    }
  }
};

}  // namespace

std::optional<ModelOutline> OutlineOf(std::string_view text) {
  // This also refuses what says that it is in another encoding.
  const std::unique_ptr<std::remove_pointer_t<XML_Parser>, decltype(&XML_ParserFree)> parser(
      XML_ParserCreateNS("UTF-8", '|'), &XML_ParserFree);
  if (!parser) {
    throw std::bad_alloc();
  }
  const std::string_view start = text.substr(0, std::min(text.find('>'), text.size()));
  if (const std::size_t encoding = start.find("encoding=");
      start.starts_with("<?xml") && encoding != std::string_view::npos) {
    std::string name(start.substr(encoding + 10, 5));
    std::ranges::transform(name, name.begin(), [](char c) {
      return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    });
    if (name != "UTF-8") {
      return std::nullopt;
    }
  }
  Outliner outliner(parser.get());
  XML_SetUserData(parser.get(), &outliner);
  XML_SetElementHandler(
      parser.get(),
      [](void* data, const XML_Char* name, const XML_Char** attributes) {
        Outliner::Guard(data, [&](Outliner& self) { self.Start(name, attributes); });
      },
      [](void* data, const XML_Char*) {
        Outliner::Guard(data, [](Outliner& self) { self.End(); });
      });
  XML_SetStartDoctypeDeclHandler(
      parser.get(), [](void* data, const XML_Char*, const XML_Char*, const XML_Char*, int) {
        auto& self = *static_cast<Outliner*>(data);
        self.failed = true;
        XML_StopParser(self.parser, XML_FALSE);
      });
  constexpr std::size_t kPiece = std::size_t{1} << 20;
  std::string_view rest = text;
  while (true) {
    const std::string_view piece = rest.substr(0, kPiece);
    rest.remove_prefix(piece.size());
    if (XML_Parse(parser.get(), piece.data(), static_cast<int>(piece.size()),
                  rest.empty() ? XML_TRUE : XML_FALSE) != XML_STATUS_OK) {
      return std::nullopt;
    }
    if (rest.empty()) {
      break;
    }
  }
  return outliner.failed || outliner.result.build.end == 0 || outliner.result.resources.end == 0
             ? std::nullopt
             : std::optional(std::move(outliner.result));
}

StartTag::StartTag(std::string_view text) {
  text.remove_prefix(1);
  const std::size_t name_end = text.find_first_of(" \t\r\n/>");
  name_ = text.substr(0, name_end);
  text.remove_prefix(name_end);
  while (true) {
    text.remove_prefix(std::min(text.find_first_not_of(kSpace), text.size()));
    if (text.empty() || text.front() == '>' || text.front() == '/') {
      is_empty_ = text.starts_with('/');
      return;
    }
    const std::size_t equals = text.find('=');
    const std::string_view name = text.substr(0, std::min(equals, text.find_first_of(kSpace)));
    text.remove_prefix(text.find_first_of("\"'", equals));
    const char quote = text.front();
    const std::size_t end = text.find(quote, 1);
    std::string value;
    for (const char c : text.substr(1, end - 1)) {
      value += c == '"' ? "&quot;" : std::string(1, c);
    }
    attributes_.emplace_back(name, std::move(value));
    text.remove_prefix(end + 1);
  }
}

std::optional<std::string_view> StartTag::Get(std::string_view attribute) const {
  const auto found =
      std::ranges::find(attributes_, attribute, &std::pair<std::string, std::string>::first);
  return found != attributes_.end() ? std::optional<std::string_view>(found->second) : std::nullopt;
}

void StartTag::Set(std::string_view attribute, std::string value) {
  const auto found =
      std::ranges::find(attributes_, attribute, &std::pair<std::string, std::string>::first);
  if (found != attributes_.end()) {
    found->second = std::move(value);
  } else {
    attributes_.emplace_back(attribute, std::move(value));
  }
}

void StartTag::Remove(std::string_view attribute) {
  std::erase_if(attributes_, [&](const auto& entry) { return entry.first == attribute; });
}

std::optional<std::string> StartTag::PrefixFor(std::string_view name_space) const {
  constexpr std::string_view kDeclaration = "xmlns";
  for (const auto& [name, value] : attributes_) {
    if (value != name_space || !name.starts_with(kDeclaration)) {
      continue;
    }
    if (name == kDeclaration) {
      return std::string();
    }
    if (name[kDeclaration.size()] == ':') {
      return name.substr(kDeclaration.size() + 1);
    }
  }
  return std::nullopt;
}

std::string StartTag::ToText() const {
  std::string result = "<" + name_;
  for (const auto& [name, value] : attributes_) {
    result.append(" ").append(name).append("=\"").append(value).append("\"");
  }
  return result + (is_empty_ ? "/>" : ">");
}

}  // namespace mulciber
