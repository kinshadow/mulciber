// What an SVG file shows, as areas with a color.
#ifndef MULCIBER_PLUGINS_SVG_DRAWING_H_
#define MULCIBER_PLUGINS_SVG_DRAWING_H_

#include <manifold/cross_section.h>

#include <functional>
#include <pugixml.hpp>
#include <string>
#include <vector>

#include "svg/style.h"

namespace mulciber_svg {

struct Shape {
  manifold::CrossSection area;  // In millimeters, with y up.
  Color color = 0;
  double opacity = 1;
};

struct Drawing {
  std::vector<Shape> shapes;  // Later ones cover those before.
  bool has_unit = false;      // True if the file says how large it is.
  // What isn't read, such as "text".
  std::vector<std::string> left_out;
};

// `on_element` is called now and then, and may throw. Throws PluginError if this isn't an SVG file,
// or a much too large one.
Drawing ReadDrawing(const pugi::xml_document& document, const std::function<void()>& on_element);

}  // namespace mulciber_svg

#endif  // MULCIBER_PLUGINS_SVG_DRAWING_H_
