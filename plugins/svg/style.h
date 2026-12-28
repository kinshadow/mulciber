// How the elements of an SVG file look, from attributes and style sheets.
#ifndef MULCIBER_PLUGINS_SVG_STYLE_H_
#define MULCIBER_PLUGINS_SVG_STYLE_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <pugixml.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace mulciber_svg {

// As 0xRRGGBB.
using Color = std::uint32_t;

// Without a prefix such as "svg:".
std::string_view NameOf(const pugi::xml_node& node);

std::string_view Trimmed(std::string_view text);

// Nothing if it isn't a color.
std::optional<Color> ParseColor(std::string_view text);

// What "url(#name)" at the start of `text` refers to, or empty.
std::string_view ReferenceOf(std::string_view text);

using Declarations = std::map<std::string, std::string, std::less<>>;

// The style sheets of a file. Knows names, classes, ids and what is inside of what.
class StyleSheet {
 public:
  void Add(std::string_view css);

  // What the element itself says: attributes, then style sheets, then its own style.
  Declarations StyleOf(const pugi::xml_node& node) const;

 private:
  struct Simple {
    std::string name;  // Empty for any.
    std::vector<std::string> ids;
    std::vector<std::string> classes;
  };
  struct Rule {
    std::vector<Simple> path;  // From outside to the element.
    std::size_t weight = 0;
    std::size_t declarations = 0;
  };

  static std::optional<Rule> ParseSelector(std::string_view text);
  static bool Fits(const Simple& simple, const pugi::xml_node& node);
  static bool Fits(const Rule& rule, const pugi::xml_node& node);

  std::vector<Rule> rules_;  // Later ones win.
  std::vector<Declarations> declarations_;
};

}  // namespace mulciber_svg

#endif  // MULCIBER_PLUGINS_SVG_STYLE_H_
