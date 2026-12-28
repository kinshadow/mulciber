#include "svg/style.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <system_error>
#include <utility>

#include "svg/path.h"

namespace mulciber_svg {
namespace {

struct Named {
  std::string_view name;
  Color color;
};

// The names of CSS, sorted.
constexpr std::array kNames = {
    Named{"aliceblue", 0xf0f8ff},
    Named{"antiquewhite", 0xfaebd7},
    Named{"aqua", 0x00ffff},
    Named{"aquamarine", 0x7fffd4},
    Named{"azure", 0xf0ffff},
    Named{"beige", 0xf5f5dc},
    Named{"bisque", 0xffe4c4},
    Named{"black", 0x000000},
    Named{"blanchedalmond", 0xffebcd},
    Named{"blue", 0x0000ff},
    Named{"blueviolet", 0x8a2be2},
    Named{"brown", 0xa52a2a},
    Named{"burlywood", 0xdeb887},
    Named{"cadetblue", 0x5f9ea0},
    Named{"chartreuse", 0x7fff00},
    Named{"chocolate", 0xd2691e},
    Named{"coral", 0xff7f50},
    Named{"cornflowerblue", 0x6495ed},
    Named{"cornsilk", 0xfff8dc},
    Named{"crimson", 0xdc143c},
    Named{"cyan", 0x00ffff},
    Named{"darkblue", 0x00008b},
    Named{"darkcyan", 0x008b8b},
    Named{"darkgoldenrod", 0xb8860b},
    Named{"darkgray", 0xa9a9a9},
    Named{"darkgreen", 0x006400},
    Named{"darkgrey", 0xa9a9a9},
    Named{"darkkhaki", 0xbdb76b},
    Named{"darkmagenta", 0x8b008b},
    Named{"darkolivegreen", 0x556b2f},
    Named{"darkorange", 0xff8c00},
    Named{"darkorchid", 0x9932cc},
    Named{"darkred", 0x8b0000},
    Named{"darksalmon", 0xe9967a},
    Named{"darkseagreen", 0x8fbc8f},
    Named{"darkslateblue", 0x483d8b},
    Named{"darkslategray", 0x2f4f4f},
    Named{"darkslategrey", 0x2f4f4f},
    Named{"darkturquoise", 0x00ced1},
    Named{"darkviolet", 0x9400d3},
    Named{"deeppink", 0xff1493},
    Named{"deepskyblue", 0x00bfff},
    Named{"dimgray", 0x696969},
    Named{"dimgrey", 0x696969},
    Named{"dodgerblue", 0x1e90ff},
    Named{"firebrick", 0xb22222},
    Named{"floralwhite", 0xfffaf0},
    Named{"forestgreen", 0x228b22},
    Named{"fuchsia", 0xff00ff},
    Named{"gainsboro", 0xdcdcdc},
    Named{"ghostwhite", 0xf8f8ff},
    Named{"gold", 0xffd700},
    Named{"goldenrod", 0xdaa520},
    Named{"gray", 0x808080},
    Named{"green", 0x008000},
    Named{"greenyellow", 0xadff2f},
    Named{"grey", 0x808080},
    Named{"honeydew", 0xf0fff0},
    Named{"hotpink", 0xff69b4},
    Named{"indianred", 0xcd5c5c},
    Named{"indigo", 0x4b0082},
    Named{"ivory", 0xfffff0},
    Named{"khaki", 0xf0e68c},
    Named{"lavender", 0xe6e6fa},
    Named{"lavenderblush", 0xfff0f5},
    Named{"lawngreen", 0x7cfc00},
    Named{"lemonchiffon", 0xfffacd},
    Named{"lightblue", 0xadd8e6},
    Named{"lightcoral", 0xf08080},
    Named{"lightcyan", 0xe0ffff},
    Named{"lightgoldenrodyellow", 0xfafad2},
    Named{"lightgray", 0xd3d3d3},
    Named{"lightgreen", 0x90ee90},
    Named{"lightgrey", 0xd3d3d3},
    Named{"lightpink", 0xffb6c1},
    Named{"lightsalmon", 0xffa07a},
    Named{"lightseagreen", 0x20b2aa},
    Named{"lightskyblue", 0x87cefa},
    Named{"lightslategray", 0x778899},
    Named{"lightslategrey", 0x778899},
    Named{"lightsteelblue", 0xb0c4de},
    Named{"lightyellow", 0xffffe0},
    Named{"lime", 0x00ff00},
    Named{"limegreen", 0x32cd32},
    Named{"linen", 0xfaf0e6},
    Named{"magenta", 0xff00ff},
    Named{"maroon", 0x800000},
    Named{"mediumaquamarine", 0x66cdaa},
    Named{"mediumblue", 0x0000cd},
    Named{"mediumorchid", 0xba55d3},
    Named{"mediumpurple", 0x9370db},
    Named{"mediumseagreen", 0x3cb371},
    Named{"mediumslateblue", 0x7b68ee},
    Named{"mediumspringgreen", 0x00fa9a},
    Named{"mediumturquoise", 0x48d1cc},
    Named{"mediumvioletred", 0xc71585},
    Named{"midnightblue", 0x191970},
    Named{"mintcream", 0xf5fffa},
    Named{"mistyrose", 0xffe4e1},
    Named{"moccasin", 0xffe4b5},
    Named{"navajowhite", 0xffdead},
    Named{"navy", 0x000080},
    Named{"oldlace", 0xfdf5e6},
    Named{"olive", 0x808000},
    Named{"olivedrab", 0x6b8e23},
    Named{"orange", 0xffa500},
    Named{"orangered", 0xff4500},
    Named{"orchid", 0xda70d6},
    Named{"palegoldenrod", 0xeee8aa},
    Named{"palegreen", 0x98fb98},
    Named{"paleturquoise", 0xafeeee},
    Named{"palevioletred", 0xdb7093},
    Named{"papayawhip", 0xffefd5},
    Named{"peachpuff", 0xffdab9},
    Named{"peru", 0xcd853f},
    Named{"pink", 0xffc0cb},
    Named{"plum", 0xdda0dd},
    Named{"powderblue", 0xb0e0e6},
    Named{"purple", 0x800080},
    Named{"rebeccapurple", 0x663399},
    Named{"red", 0xff0000},
    Named{"rosybrown", 0xbc8f8f},
    Named{"royalblue", 0x4169e1},
    Named{"saddlebrown", 0x8b4513},
    Named{"salmon", 0xfa8072},
    Named{"sandybrown", 0xf4a460},
    Named{"seagreen", 0x2e8b57},
    Named{"seashell", 0xfff5ee},
    Named{"sienna", 0xa0522d},
    Named{"silver", 0xc0c0c0},
    Named{"skyblue", 0x87ceeb},
    Named{"slateblue", 0x6a5acd},
    Named{"slategray", 0x708090},
    Named{"slategrey", 0x708090},
    Named{"snow", 0xfffafa},
    Named{"springgreen", 0x00ff7f},
    Named{"steelblue", 0x4682b4},
    Named{"tan", 0xd2b48c},
    Named{"teal", 0x008080},
    Named{"thistle", 0xd8bfd8},
    Named{"tomato", 0xff6347},
    Named{"turquoise", 0x40e0d0},
    Named{"violet", 0xee82ee},
    Named{"wheat", 0xf5deb3},
    Named{"white", 0xffffff},
    Named{"whitesmoke", 0xf5f5f5},
    Named{"yellow", 0xffff00},
    Named{"yellowgreen", 0x9acd32},
};
static_assert(std::ranges::is_sorted(kNames, {}, &Named::name));

constexpr std::string_view kSpace = " \t\r\n\f";

std::string Lower(std::string_view text) {
  std::string result(text);
  for (char& c : result) {
    c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  }
  return result;
}

std::optional<Color> ParseHex(std::string_view digits) {
  std::uint32_t value = 0;
  const char* const end = digits.data() + digits.size();
  const auto [last, error] = std::from_chars(digits.data(), end, value, 16);
  if (error != std::errc() || last != end) {
    return std::nullopt;
  }
  switch (digits.size()) {
    case 4:
      value >>= 4U;  // Without how solid it is.
      [[fallthrough]];
    case 3:
      return ((value >> 8U & 0xFU) << 16U | (value >> 4U & 0xFU) << 8U | (value & 0xFU)) * 0x11U;
    case 8:
      return value >> 8U;
    case 6:
      return value;
    default:
      return std::nullopt;
  }
}

std::optional<Color> ParseRgb(std::string_view text) {
  Scanner scanner(text);
  const std::string_view name = scanner.Word();
  if ((name != "rgb" && name != "rgba") || !scanner.Skip('(')) {
    return std::nullopt;
  }
  Color color = 0;
  for (int i = 0; i < 3; ++i) {
    auto value = scanner.Number();
    if (!value) {
      return std::nullopt;
    }
    if (scanner.Skip('%')) {
      *value *= 2.55;
    }
    color = color << 8U | static_cast<Color>(std::lround(std::clamp(*value, 0.0, 255.0)));
  }
  return color;
}

// Splits "name: value; ..." into `to`.
void ParseDeclarations(std::string_view text, Declarations& to) {
  while (!text.empty()) {
    const std::size_t end = std::min(text.find(';'), text.size());
    const std::string_view one = text.substr(0, end);
    text.remove_prefix(std::min(end + 1, text.size()));
    const std::size_t colon = one.find(':');
    if (colon == std::string_view::npos) {
      continue;
    }
    std::string_view value = one.substr(colon + 1);
    value = Trimmed(value.substr(0, value.find("!important")));
    to.insert_or_assign(Lower(Trimmed(one.substr(0, colon))), std::string(value));
  }
}

std::string WithoutComments(std::string_view css) {
  std::string result;
  while (true) {
    const std::size_t start = css.find("/*");
    result += css.substr(0, start);
    const std::size_t end = start == std::string_view::npos ? start : css.find("*/", start + 2);
    if (end == std::string_view::npos) {
      return result;
    }
    css.remove_prefix(end + 2);
  }
}

// After the "}" that belongs to a "{" before `start`.
std::size_t EndOfBlock(std::string_view css, std::size_t start) {
  int depth = 1;
  while (start < css.size() && depth > 0) {
    depth += css[start] == '{' ? 1 : 0;
    depth -= css[start] == '}' ? 1 : 0;
    ++start;
  }
  return start;
}

bool HasWord(std::string_view words, std::string_view wanted) {
  while (true) {
    words = Trimmed(words);
    if (words.empty()) {
      return false;
    }
    const std::string_view word = words.substr(0, words.find_first_of(kSpace));
    if (word == wanted) {
      return true;
    }
    words.remove_prefix(word.size());
  }
}

}  // namespace

std::string_view NameOf(const pugi::xml_node& node) {
  const std::string_view name = node.name();
  const std::size_t colon = name.find(':');
  return colon == std::string_view::npos ? name : name.substr(colon + 1);
}

std::string_view Trimmed(std::string_view text) {
  const std::size_t start = text.find_first_not_of(kSpace);
  if (start == std::string_view::npos) {
    return {};
  }
  return text.substr(start, text.find_last_not_of(kSpace) - start + 1);
}

std::optional<Color> ParseColor(std::string_view text) {
  const std::string name = Lower(Trimmed(text));
  if (name.starts_with('#')) {
    return ParseHex(std::string_view(name).substr(1));
  }
  const auto known = std::ranges::lower_bound(kNames, name, {}, &Named::name);
  if (known != kNames.end() && known->name == name) {
    return known->color;
  }
  return ParseRgb(name);
}

std::string_view ReferenceOf(std::string_view text) {
  text = Trimmed(text);
  if (!text.starts_with("url(")) {
    return {};
  }
  text = text.substr(4, text.find(')') - 4);
  const std::size_t start = text.find('#');
  if (start == std::string_view::npos) {
    return {};
  }
  text.remove_prefix(start + 1);
  return text.substr(0, text.find_first_of("\"' "));
}

void StyleSheet::Add(std::string_view css) {
  const std::string text = WithoutComments(css);
  std::string_view rest = text;
  while (true) {
    rest = Trimmed(rest);
    const std::size_t open = rest.find('{');
    if (rest.starts_with('@')) {
      // Rules for other media, fonts and the like.
      const std::size_t end = rest.find(';');
      if (end < open) {
        rest.remove_prefix(end + 1);
        continue;
      }
    }
    if (open == std::string_view::npos) {
      break;
    }
    const std::size_t end = EndOfBlock(rest, open + 1);
    if (!rest.starts_with('@')) {
      Declarations declarations;
      ParseDeclarations(rest.substr(open + 1, end - open - 2), declarations);
      declarations_.push_back(std::move(declarations));
      std::string_view selectors = rest.substr(0, open);
      while (!selectors.empty()) {
        const std::size_t comma = std::min(selectors.find(','), selectors.size());
        if (auto rule = ParseSelector(selectors.substr(0, comma))) {
          rule->declarations = declarations_.size() - 1;
          rules_.push_back(*std::move(rule));
        }
        selectors.remove_prefix(std::min(comma + 1, selectors.size()));
      }
    }
    rest.remove_prefix(end);
  }
  std::ranges::stable_sort(rules_, {}, &Rule::weight);
}

std::optional<StyleSheet::Rule> StyleSheet::ParseSelector(std::string_view text) {
  Rule rule;
  text = Trimmed(text);
  if (text.empty() || text.find_first_of(">+~:[") != std::string_view::npos) {
    return std::nullopt;
  }
  while (!text.empty()) {
    std::string_view one = text.substr(0, text.find_first_of(kSpace));
    text = Trimmed(text.substr(one.size()));
    Simple simple;
    while (!one.empty()) {
      const std::string_view piece = one.substr(0, one.find_first_of(".#", 1));
      one.remove_prefix(piece.size());
      if (piece.starts_with('.')) {
        simple.classes.emplace_back(piece.substr(1));
        rule.weight += 1000;
      } else if (piece.starts_with('#')) {
        simple.ids.emplace_back(piece.substr(1));
        rule.weight += 1000000;
      } else if (piece != "*") {
        simple.name = piece;
        rule.weight += 1;
      }
    }
    rule.path.push_back(std::move(simple));
  }
  return rule;
}

bool StyleSheet::Fits(const Simple& simple, const pugi::xml_node& node) {
  const std::string_view id = node.attribute("id").value();
  const std::string_view classes = node.attribute("class").value();
  return (simple.name.empty() || simple.name == NameOf(node)) &&
         std::ranges::all_of(simple.ids, [&](const std::string& wanted) { return wanted == id; }) &&
         std::ranges::all_of(simple.classes,
                             [&](const std::string& wanted) { return HasWord(classes, wanted); });
}

bool StyleSheet::Fits(const Rule& rule, const pugi::xml_node& node) {
  if (!Fits(rule.path.back(), node)) {
    return false;
  }
  std::size_t left = rule.path.size() - 1;
  for (pugi::xml_node outer = node.parent(); outer && left > 0; outer = outer.parent()) {
    if (Fits(rule.path[left - 1], outer)) {
      --left;
    }
  }
  return left == 0;
}

Declarations StyleSheet::StyleOf(const pugi::xml_node& node) const {
  Declarations result;
  for (const pugi::xml_attribute& attribute : node.attributes()) {
    result.insert_or_assign(attribute.name(), std::string(Trimmed(attribute.value())));
  }
  for (const Rule& rule : rules_) {
    if (Fits(rule, node)) {
      for (const auto& [name, value] : declarations_[rule.declarations]) {
        result.insert_or_assign(name, value);
      }
    }
  }
  ParseDeclarations(node.attribute("style").value(), result);
  return result;
}

}  // namespace mulciber_svg
