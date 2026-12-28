#include "svg/drawing.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "mulciber_plugin.hpp"
#include "svg/path.h"
#include "svg/stroke.h"

namespace mulciber_svg {
namespace {

using manifold::CrossSection;
using mulciber_sdk::PluginError;

constexpr double kMmPerPixel = 25.4 / 96;  // As CSS says.

struct Length {
  double pixels = 0;
  bool is_real = false;  // In millimeters, inches and so on.
};

// `whole` is what 100% is. Nothing if it can't be read.
std::optional<Length> ParseLength(std::string_view text, double whole) {
  Scanner scanner(text);
  const auto number = scanner.Number();
  if (!number) {
    return std::nullopt;
  }
  if (scanner.Skip('%')) {
    return Length{*number * whole / 100};
  }
  const std::string_view unit = scanner.Word();
  struct Unit {
    std::string_view name;
    double pixels;
    bool is_real;
  };
  constexpr double kEm = 16;  // The usual size of letters.
  for (const Unit& known :
       {Unit{"", 1, false}, Unit{"px", 1, false}, Unit{"mm", 96 / 25.4, true},
        Unit{"cm", 96 / 2.54, true}, Unit{"in", 96, true}, Unit{"pt", 96.0 / 72, true},
        Unit{"pc", 16, true}, Unit{"em", kEm, false}, Unit{"ex", kEm / 2, false}}) {
    if (known.name == unit) {
      return Length{*number * known.pixels, known.is_real};
    }
  }
  return std::nullopt;
}

struct Box {
  Point corner{0, 0};
  Point size{0, 0};
};

std::optional<Box> ParseViewBox(std::string_view text) {
  Scanner scanner(text);
  const auto x = scanner.Number();
  const auto y = scanner.Number();
  const auto width = scanner.Number();
  const auto height = scanner.Number();
  if (!x || !y || !width || !height || *width <= 0 || *height <= 0) {
    return std::nullopt;
  }
  return Box{{*x, *y}, {*width, *height}};
}

// Puts `view` into a box with a corner at zero.
Transform FitInto(Point size, const Box& view, std::string_view aspect) {
  Point scale = {size.x / view.size.x, size.y / view.size.y};
  Point place = {0, 0};
  if (!aspect.starts_with("none")) {
    const bool fills = aspect.find("slice") != std::string_view::npos;
    const double both = fills ? std::max(scale.x, scale.y) : std::min(scale.x, scale.y);
    const auto part = [&](std::string_view at_start, std::string_view at_end) {
      if (aspect.find(at_start) != std::string_view::npos) {
        return 0.0;
      }
      return aspect.find(at_end) != std::string_view::npos ? 1.0 : 0.5;
    };
    place = {(size.x - view.size.x * both) * part("xMin", "xMax"),
             (size.y - view.size.y * both) * part("YMin", "YMax")};
    scale = {both, both};
  }
  return Transform{.a = scale.x, .d = scale.y, .e = place.x, .f = place.y} *
         Transform{.e = -view.corner.x, .f = -view.corner.y};
}

struct Paint {
  bool is_none = false;
  bool is_current = false;  // The color of "color".
  Color color = 0;
  double opacity = 1;
};

struct Style {
  // What elements inside get too.
  Color current = 0;
  Paint fill = {};
  Paint stroke = {.is_none = true};
  double fill_opacity = 1;
  double stroke_opacity = 1;
  bool fills_even_odd = false;
  bool clips_even_odd = false;
  bool is_visible = true;
  Pen pen = {};
  double opacity = 1;  // Of the element with everything around it.
  // Only for the element itself.
  bool is_shown = true;
  std::string clip = {};
};

struct State {
  Style style = {};
  Transform transform = {};  // To millimeters.
  Point view{0, 0};          // What 100% is.
  std::optional<CrossSection> clip = std::nullopt;
  int depth = 0;
};

class Reader {
 public:
  Reader(const pugi::xml_document& document, const std::function<void()>& on_element)
      : document_(document), on_element_(on_element) {}

  Drawing Read() {
    pugi::xml_node root;
    for (const pugi::xml_node& node : document_.children()) {
      if (node.type() == pugi::node_element) {
        root = node;
      }
    }
    if (NameOf(root) != "svg") {
      throw PluginError(MULCIBER_DAMAGED, "It isn't an SVG file.");
    }
    Collect();
    const auto view = ParseViewBox(root.attribute("viewBox").value());
    const Point usual = view ? view->size : Point{300, 150};
    const auto width = ParseLength(root.attribute("width").value(), usual.x);
    const auto height = ParseLength(root.attribute("height").value(), usual.y);
    Point size = usual;
    if (width && width->pixels > 0) {
      size.x = width->pixels;
      size.y = height && height->pixels > 0 ? height->pixels : usual.y * size.x / usual.x;
    } else if (height && height->pixels > 0) {
      size = {usual.x * height->pixels / usual.y, height->pixels};
    }
    drawing_.has_unit = (width && width->is_real) || (height && height->is_real);

    State state;
    state.transform = {.a = kMmPerPixel, .d = -kMmPerPixel, .f = size.y * kMmPerPixel};
    state.view = size;
    if (view) {
      state.transform =
          state.transform * FitInto(size, *view, root.attribute("preserveAspectRatio").value());
      state.view = view->size;
    }
    // Small drawings are often made larger.
    tolerance_mm_ = std::clamp(std::max(size.x, size.y) * kMmPerPixel / 5000, 0.0001, 0.01);
    if (Apply(root, state)) {
      Children(root, state);
    }
    DropFaint();
    return std::move(drawing_);
  }

 private:
  // Finds all names and style sheets, wherever they are.
  void Collect() {
    struct Walker : pugi::xml_tree_walker {
      bool for_each(pugi::xml_node& node) override {
        if (const pugi::xml_attribute id = node.attribute("id")) {
          reader->names_.emplace(id.value(), node);
        }
        if (NameOf(node) == "style") {
          for (const pugi::xml_node& text : node.children()) {
            reader->sheet_.Add(text.value());
          }
        }
        return true;
      }
      Reader* reader = nullptr;
    };
    Walker walker;
    walker.reader = this;
    pugi::xml_node start = document_.root();
    start.traverse(walker);
  }

  // Shadows and the like would hide what matters if they were solid.
  void DropFaint() {
    constexpr double kFaint = 0.5;
    const auto is_faint = [](const Shape& shape) { return shape.opacity < kFaint; };
    std::vector<Shape>& shapes = drawing_.shapes;
    if (std::ranges::any_of(shapes, is_faint) && !std::ranges::all_of(shapes, is_faint)) {
      std::erase_if(shapes, is_faint);
      LeaveOut("shapes that are mostly transparent");
    }
  }

  void LeaveOut(std::string_view what) {
    if (std::ranges::find(drawing_.left_out, what) == drawing_.left_out.end()) {
      drawing_.left_out.emplace_back(what);
    }
  }

  pugi::xml_node Find(std::string_view name) const {
    const auto found = names_.find(name);
    return found != names_.end() ? found->second : pugi::xml_node();
  }

  pugi::xml_node LinkOf(const pugi::xml_node& node) const {
    std::string_view link = node.attribute("href").value();
    if (link.empty()) {
      link = node.attribute("xlink:href").value();
    }
    return link.starts_with('#') ? Find(link.substr(1)) : pugi::xml_node();
  }

  // Of a gradient, the color of its first stop, and how solid it is on average.
  std::optional<Paint> PaintOfGradient(pugi::xml_node node) const {
    constexpr int kMostLinks = 10;
    for (int i = 0; i < kMostLinks && node; ++i) {
      Paint paint;
      double sum = 0;
      int stops = 0;
      for (const pugi::xml_node& stop : node.children()) {
        if (NameOf(stop) != "stop") {
          continue;
        }
        const Declarations style = sheet_.StyleOf(stop);
        const auto color = style.find("stop-color");
        if (stops == 0 && color != style.end()) {
          paint.color = ParseColor(color->second).value_or(0);
        }
        double opacity = 1;
        if (const auto value = style.find("stop-opacity"); value != style.end()) {
          ReadOpacity(value->second, opacity);
        }
        sum += opacity;
        ++stops;
      }
      if (stops > 0) {
        paint.opacity = sum / stops;
        return paint;
      }
      node = LinkOf(node);
    }
    return std::nullopt;
  }

  void ReadPaint(std::string_view text, Paint& paint) {
    const std::string_view reference = ReferenceOf(text);
    if (!reference.empty()) {
      constexpr Color kGray = 0x808080;
      const auto gradient = PaintOfGradient(Find(reference));
      LeaveOut(gradient ? "gradients" : "patterns");
      paint = gradient.value_or(Paint{.color = kGray});
    } else if (text == "none" || text == "transparent") {
      paint = {.is_none = true};
    } else if (text == "currentColor" || text == "currentcolor") {
      paint = {.is_current = true};
    } else if (const auto color = ParseColor(text)) {
      paint = {.color = *color};
    }
  }

  static void ReadOpacity(std::string_view text, double& opacity) {
    Scanner scanner(text);
    if (const auto number = scanner.Number()) {
      opacity = std::clamp(scanner.Skip('%') ? *number / 100 : *number, 0.0, 1.0);
    }
  }

  void ReadDashes(std::string_view text, double whole, Pen& pen) {
    pen.dashes.clear();
    while (!text.empty()) {
      const std::size_t end = std::min(text.find_first_of(", \t\r\n"), text.size());
      if (end > 0) {
        const auto length = ParseLength(text.substr(0, end), whole);
        if (!length || length->pixels < 0) {
          pen.dashes.clear();  // Also for "none".
          return;
        }
        pen.dashes.push_back(length->pixels);
      }
      text.remove_prefix(std::min(end + 1, text.size()));
    }
    if (pen.dashes.size() % 2 != 0) {
      const std::vector<double> once = pen.dashes;
      pen.dashes.insert(pen.dashes.end(), once.begin(), once.end());
    }
  }

  void ReadStyle(const pugi::xml_node& node, Point view, Style& style) {
    style.is_shown = true;
    style.clip.clear();
    const double whole = std::hypot(view.x, view.y) / std::sqrt(2.0);
    for (const auto& [name, value] : sheet_.StyleOf(node)) {
      if (value == "inherit") {
        continue;
      }
      if (name == "color") {
        style.current = ParseColor(value).value_or(style.current);
      } else if (name == "fill") {
        ReadPaint(value, style.fill);
      } else if (name == "stroke") {
        ReadPaint(value, style.stroke);
      } else if (name == "fill-opacity") {
        ReadOpacity(value, style.fill_opacity);
      } else if (name == "stroke-opacity") {
        ReadOpacity(value, style.stroke_opacity);
      } else if (name == "opacity") {
        double opacity = 1;
        ReadOpacity(value, opacity);
        style.opacity *= opacity;
      } else if (name == "display") {
        style.is_shown = style.is_shown && value != "none";
      } else if (name == "visibility") {
        style.is_visible = value == "visible";
      } else if (name == "fill-rule") {
        style.fills_even_odd = value == "evenodd";
      } else if (name == "clip-rule") {
        style.clips_even_odd = value == "evenodd";
      } else if (name == "clip-path") {
        style.clip = ReferenceOf(value);
      } else if (name == "mask" && value != "none") {
        LeaveOut("masks");
      } else {
        ReadPen(name, value, whole, style.pen);
      }
    }
  }

  void ReadPen(std::string_view name, std::string_view value, double whole, Pen& pen) {
    if (name == "stroke-width") {
      const auto width = ParseLength(value, whole);
      pen.width = width ? width->pixels : pen.width;
    } else if (name == "stroke-linecap") {
      pen.cap = value == "round" ? Cap::kRound : value == "square" ? Cap::kSquare : Cap::kButt;
    } else if (name == "stroke-linejoin") {
      pen.join = value == "round" ? Join::kRound : value == "bevel" ? Join::kBevel : Join::kMiter;
    } else if (name == "stroke-miterlimit") {
      pen.miter_limit = Scanner(value).Number().value_or(pen.miter_limit);
    } else if (name == "stroke-dasharray") {
      ReadDashes(value, whole, pen);
    } else if (name == "stroke-dashoffset") {
      const auto offset = ParseLength(value, whole);
      pen.dash_offset = offset ? offset->pixels : 0;
    }
  }

  void Enter(State& state) {
    // Copies of copies can grow without end.
    constexpr int kMostElements = 200000;
    constexpr int kMostDepth = 200;
    if (++elements_ > kMostElements || ++state.depth > kMostDepth) {
      throw PluginError(MULCIBER_UNSUPPORTED, "It has too many shapes.");
    }
    on_element_();
  }

  // Takes over what an element says about itself. False if it isn't shown.
  bool Apply(const pugi::xml_node& node, State& state) {
    ReadStyle(node, state.view, state.style);
    if (!state.style.is_shown) {
      return false;
    }
    if (const pugi::xml_attribute transform = node.attribute("transform")) {
      if (const auto parsed = ParseTransform(transform.value())) {
        state.transform = state.transform * *parsed;
      } else {
        LeaveOut("some transforms");
      }
    }
    if (!state.style.clip.empty()) {
      Clip(Find(state.style.clip), state);
    }
    return true;
  }

  void Clip(const pugi::xml_node& node, State& state) {
    if (NameOf(node) != "clipPath") {
      return;
    }
    if (std::string_view(node.attribute("clipPathUnits").value()) == "objectBoundingBox") {
      LeaveOut("some clip paths");
      return;
    }
    // Reads its shapes as if they were drawn, but keeps them apart.
    State inside{.transform = state.transform, .view = state.view, .depth = state.depth};
    Enter(inside);
    std::vector<Shape> outer = std::exchange(drawing_.shapes, {});
    const bool was_clip = std::exchange(is_clip_, true);
    if (Apply(node, inside)) {
      Children(node, inside);
    }
    is_clip_ = was_clip;
    std::vector<CrossSection> areas;
    for (Shape& shape : std::exchange(drawing_.shapes, std::move(outer))) {
      areas.push_back(std::move(shape.area));
    }
    const CrossSection area = CrossSection::BatchBoolean(areas, manifold::OpType::Add);
    state.clip = state.clip ? *state.clip ^ area : area;
  }

  void Children(const pugi::xml_node& node, const State& state) {
    for (const pugi::xml_node& child : node.children()) {
      if (child.type() == pugi::node_element) {
        Element(child, state);
      }
    }
  }

  void Element(const pugi::xml_node& node, State state) {
    Enter(state);
    const std::string_view name = NameOf(node);
    if (name == "text" || name == "image" || name == "foreignObject") {
      LeaveOut(name == "image" ? "pictures" : "text");
    } else if (name == "g" || name == "a" || name == "switch") {
      if (Apply(node, state)) {
        Children(node, state);
      }
    } else if (name == "svg") {
      if (Apply(node, state)) {
        Inner(node, Lengths(node, "width", "height", state.view, state.view), state);
      }
    } else if (name == "use") {
      Use(node, state);
    } else if (const auto lines = LinesOf(node, state); !lines.empty() && Apply(node, state)) {
      Draw(lines, state);
    }
  }

  // An <svg> or <symbol> inside of another.
  void Inner(const pugi::xml_node& node, Point size, State state) {
    const Point corner = Lengths(node, "x", "y", state.view, {0, 0});
    state.transform = state.transform * Transform{.e = corner.x, .f = corner.y};
    state.view = size;
    if (const auto view = ParseViewBox(node.attribute("viewBox").value())) {
      state.transform =
          state.transform * FitInto(size, *view, node.attribute("preserveAspectRatio").value());
      state.view = view->size;
    }
    Children(node, state);
  }

  void Use(const pugi::xml_node& node, State state) {
    const pugi::xml_node target = LinkOf(node);
    if (!target || !Apply(node, state)) {
      return;
    }
    const Point corner = Lengths(node, "x", "y", state.view, {0, 0});
    state.transform = state.transform * Transform{.e = corner.x, .f = corner.y};
    const std::string_view name = NameOf(target);
    if (name != "symbol" && name != "svg") {
      Element(target, state);
      return;
    }
    const Point size = Lengths(target, "width", "height", state.view, state.view);
    if (Apply(target, state)) {
      Inner(target, Lengths(node, "width", "height", state.view, size), state);
    }
  }

  static double LengthOf(const pugi::xml_node& node, const char* name, double whole, double usual) {
    const auto length = ParseLength(node.attribute(name).value(), whole);
    return length ? length->pixels : usual;
  }

  static Point Lengths(const pugi::xml_node& node, const char* x, const char* y, Point whole,
                       Point usual) {
    return {LengthOf(node, x, whole.x, usual.x), LengthOf(node, y, whole.y, usual.y)};
  }

  // Empty for elements that aren't shapes.
  std::vector<Line> LinesOf(const pugi::xml_node& node, const State& state) {
    const std::string_view name = NameOf(node);
    // The transform of the element itself can make it larger too.
    const auto own = ParseTransform(node.attribute("transform").value()).value_or(Transform{});
    const double scale = (state.transform * own).Scale();
    if (!(scale > 0) || !std::isfinite(scale)) {
      return {};
    }
    const double tolerance = tolerance_mm_ / scale;
    if (name == "path") {
      ParsedPath path = ParsePath(node.attribute("d").value(), tolerance);
      if (!path.is_whole) {
        LeaveOut("the rest of a path with a mistake");
      }
      return std::move(path.lines);
    }
    if (name == "rect") {
      const Point size = Lengths(node, "width", "height", state.view, {0, 0});
      if (size.x <= 0 || size.y <= 0) {
        return {};
      }
      const double radius_x = LengthOf(node, "rx", state.view.x, -1);
      const double radius_y = LengthOf(node, "ry", state.view.y, -1);
      const Point radius = {radius_x >= 0 ? radius_x : radius_y,
                            radius_y >= 0 ? radius_y : radius_x};
      return {RoundedBox(Lengths(node, "x", "y", state.view, {0, 0}), size, radius, tolerance)};
    }
    if (name == "circle" || name == "ellipse") {
      const double whole = std::hypot(state.view.x, state.view.y) / std::sqrt(2.0);
      const double circle = LengthOf(node, "r", whole, 0);
      const Point radius =
          name == "circle" ? Point{circle, circle} : Lengths(node, "rx", "ry", state.view, {0, 0});
      if (radius.x <= 0 || radius.y <= 0) {
        return {};
      }
      return {Ellipse(Lengths(node, "cx", "cy", state.view, {0, 0}), radius, tolerance)};
    }
    if (name == "line") {
      return {{{Lengths(node, "x1", "y1", state.view, {0, 0}),
                Lengths(node, "x2", "y2", state.view, {0, 0})},
               false}};
    }
    if (name == "polyline" || name == "polygon") {
      Line line{{}, name == "polygon"};
      Scanner scanner(node.attribute("points").value());
      while (const auto x = scanner.Number()) {
        const auto y = scanner.Number();
        if (!y) {
          break;
        }
        line.points.push_back({*x, *y});
      }
      return line.points.empty() ? std::vector<Line>() : std::vector<Line>{std::move(line)};
    }
    return {};
  }

  void Draw(const std::vector<Line>& lines, const State& state) {
    const Style& style = state.style;
    if (!style.is_visible) {
      return;
    }
    if (is_clip_) {
      AddShape(LoopsOf(lines), style.clips_even_odd, {}, state);
      return;
    }
    const auto seen = [&](Paint paint, double opacity) {
      paint.color = paint.is_current ? style.current : paint.color;
      paint.opacity *= paint.is_none ? 0 : opacity * style.opacity;
      return paint;
    };
    const Paint fill = seen(style.fill, style.fill_opacity);
    const Paint stroke = seen(style.stroke, style.stroke_opacity);
    if (fill.opacity > 0) {
      AddShape(LoopsOf(lines), style.fills_even_odd, fill, state);
    }
    if (stroke.opacity > 0) {
      AddShape(Outline(lines, style.pen, tolerance_mm_ / state.transform.Scale()), false, stroke,
               state);
    }
  }

  static manifold::Polygons LoopsOf(const std::vector<Line>& lines) {
    manifold::Polygons loops;
    for (const Line& line : lines) {
      if (line.points.size() > 2) {
        loops.push_back(line.points);
      }
    }
    return loops;
  }

  void AddShape(manifold::Polygons loops, bool is_even_odd, const Paint& paint,
                const State& state) {
    constexpr double kLargestMm = 100000;
    for (manifold::SimplePolygon& loop : loops) {
      for (Point& point : loop) {
        point = state.transform(point);
        if (!(std::abs(point.x) < kLargestMm && std::abs(point.y) < kLargestMm)) {
          LeaveOut("shapes that are far too large");
          return;
        }
      }
    }
    CrossSection area = is_even_odd ? CrossSection::EvenOdd(loops) : CrossSection::NonZero(loops);
    if (state.clip) {
      area ^= *state.clip;
    }
    if (!area.IsEmpty()) {
      drawing_.shapes.push_back({std::move(area), paint.color, paint.opacity});
    }
  }

  const pugi::xml_document& document_;
  const std::function<void()>& on_element_;
  std::unordered_map<std::string_view, pugi::xml_node> names_;
  StyleSheet sheet_;
  Drawing drawing_;
  double tolerance_mm_ = 0.01;
  int elements_ = 0;
  bool is_clip_ = false;
};

}  // namespace

Drawing ReadDrawing(const pugi::xml_document& document, const std::function<void()>& on_element) {
  return Reader(document, on_element).Read();
}

}  // namespace mulciber_svg
