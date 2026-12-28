// Lines and curves of an SVG file.
#ifndef MULCIBER_PLUGINS_SVG_PATH_H_
#define MULCIBER_PLUGINS_SVG_PATH_H_

#include <manifold/common.h>

#include <optional>
#include <string_view>
#include <vector>

namespace mulciber_svg {

using Point = manifold::vec2;

// x' = a x + c y + e, y' = b x + d y + f.
struct Transform {
  double a = 1;
  double b = 0;
  double c = 0;
  double d = 1;
  double e = 0;
  double f = 0;

  Point operator()(Point point) const {
    return {a * point.x + c * point.y + e, b * point.x + d * point.y + f};
  }
  // How much longer a line can become.
  double Scale() const;
};

// Does `second` first.
Transform operator*(const Transform& first, const Transform& second);

// Curves have become short lines.
struct Line {
  std::vector<Point> points;
  bool is_closed = false;
};

// Reads numbers and words that are separated by spaces and commas.
class Scanner {
 public:
  explicit Scanner(std::string_view text) : text_(text) {}

  bool IsAtEnd();
  // Leaves everything as it is if something else comes next.
  std::optional<double> Number();
  // "0" or "1", which may stand right before the next number.
  std::optional<bool> Flag();
  // The next letter, or 0 if something else comes next.
  char Letter();
  // Letters up to something else. May be empty.
  std::string_view Word();
  bool Skip(char wanted);
  std::string_view rest() const { return text_; }

 private:
  void SkipSpace();

  std::string_view text_;
};

struct ParsedPath {
  std::vector<Line> lines;
  bool is_whole = true;  // False if something was wrong. Everything before that is there.
};

// Reads the "d" of a path. Curves differ from the lines by at most `tolerance`.
ParsedPath ParsePath(std::string_view text, double tolerance);

// The four curves of an ellipse, as one line.
Line Ellipse(Point center, Point radius, double tolerance);
Line RoundedBox(Point corner, Point size, Point radius, double tolerance);

// Nothing if it can't be read.
std::optional<Transform> ParseTransform(std::string_view text);

}  // namespace mulciber_svg

#endif  // MULCIBER_PLUGINS_SVG_PATH_H_
