#include "svg/path.h"

#include <fast_float/fast_float.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <system_error>
#include <utility>

namespace mulciber_svg {
namespace {

constexpr double kPi = std::numbers::pi;

bool IsLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

double Cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }
double Dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }

int StepsOf(double wanted) {
  constexpr double kMostSteps = 1000;
  return static_cast<int>(std::clamp(std::ceil(wanted), 1.0, kMostSteps));
}

// Appends everything but the start.
void AppendCurve(std::vector<Point>& points, Point first, Point second, Point end,
                 double tolerance) {
  const Point start = points.back();
  // A bound on the second derivative tells how far a curve can be from its lines.
  const Point bend_1 = start - 2.0 * first + second;
  const Point bend_2 = first - 2.0 * second + end;
  const double bend = std::max(std::hypot(bend_1.x, bend_1.y), std::hypot(bend_2.x, bend_2.y));
  const int steps = StepsOf(std::sqrt(0.75 * bend / tolerance));
  for (int i = 1; i < steps; ++i) {
    const double t = static_cast<double>(i) / steps;
    const double u = 1 - t;
    points.push_back(u * u * u * start + 3 * u * u * t * first + 3 * u * t * t * second +
                     t * t * t * end);
  }
  points.push_back(end);
}

int StepsOfArc(double radius, double angle, double tolerance) {
  const double most = 2 * std::acos(1 - std::min(tolerance / radius, 0.3));
  return StepsOf(std::abs(angle) / most);
}

// As in "Implementation notes" of the SVG standard, "Conversion from endpoint to center
// parameterization".
void AppendArc(std::vector<Point>& points, Point radius, double degrees, bool is_large,
               bool is_sweeping, Point end, double tolerance) {
  const Point start = points.back();
  if (start == end) {
    return;
  }
  radius = {std::abs(radius.x), std::abs(radius.y)};
  if (radius.x == 0 || radius.y == 0) {
    points.push_back(end);
    return;
  }
  const double turn = degrees * kPi / 180;
  const Point along = {std::cos(turn), std::sin(turn)};
  const Point across = {-along.y, along.x};
  const Point half = (start - end) * 0.5;
  // On a circle with the radius 1.
  Point from = {Dot(half, along) / radius.x, Dot(half, across) / radius.y};
  const double distance = std::hypot(from.x, from.y);
  double to_center = 0;
  if (distance > 1) {
    radius *= distance;
    from = from / distance;
  } else {
    to_center = std::sqrt(1 / (distance * distance) - 1);
  }
  if (is_large == is_sweeping) {
    to_center = -to_center;
  }
  const Point center = Point{from.y, -from.x} * to_center;
  const Point first = from - center;
  const Point last = Point{0, 0} - from - center;
  double angle = std::atan2(Cross(first, last), Dot(first, last));
  if (is_sweeping && angle < 0) {
    angle += 2 * kPi;
  } else if (!is_sweeping && angle > 0) {
    angle -= 2 * kPi;
  }
  const Point middle =
      (start + end) * 0.5 + along * (center.x * radius.x) + across * (center.y * radius.y);
  const int steps = StepsOfArc(std::max(radius.x, radius.y), angle, tolerance);
  for (int i = 1; i < steps; ++i) {
    const double part = angle * i / steps;
    const Point at = first * std::cos(part) + Point{-first.y, first.x} * std::sin(part);
    points.push_back(middle + along * (at.x * radius.x) + across * (at.y * radius.y));
  }
  points.push_back(end);
}

class PathReader {
 public:
  PathReader(std::string_view text, double tolerance) : scanner_(text), tolerance_(tolerance) {}

  ParsedPath Read() {
    char command = 0;
    while (!scanner_.IsAtEnd()) {
      const char letter = scanner_.Letter();
      if (letter != 0) {
        command = letter;
      } else if (command == 'M') {
        command = 'L';  // More points after a move are lines.
      } else if (command == 'm') {
        command = 'l';
      } else if (command == 'z' || command == 'Z') {
        command = 0;
      }
      const bool is_move = command == 'M' || command == 'm';
      if (command == 0 || (!is_move && result_.lines.empty()) || !Do(command)) {
        result_.is_whole = false;
        break;
      }
    }
    return std::move(result_);
  }

 private:
  // The points of the line that is being drawn.
  std::vector<Point>& points() {
    if (result_.lines.back().is_closed) {
      // Goes on where the closed one started.
      result_.lines.push_back({{at_}, false});
    }
    return result_.lines.back().points;
  }

  bool ReadPoint(Point& point) {
    const auto x = scanner_.Number();
    const auto y = x ? scanner_.Number() : std::nullopt;
    if (!x || !y) {
      return false;
    }
    point = base_ + Point{*x, *y};
    return true;
  }

  void LineTo(Point end) {
    points().push_back(end);
    at_ = end;
  }

  void CurveTo(Point first, Point second, Point end) {
    AppendCurve(points(), first, second, end, tolerance_);
    at_ = end;
  }

  void QuadraticTo(Point control, Point end) {
    CurveTo(at_ + (control - at_) * (2.0 / 3), end + (control - end) * (2.0 / 3), end);
  }

  bool Do(char command) {
    const bool is_relative = command >= 'a';
    const char kind = is_relative ? static_cast<char>(command - 'a' + 'A') : command;
    base_ = is_relative ? at_ : Point{0, 0};
    // Where a smooth curve gets its first control point from.
    const Point mirrored_cubic = last_kind_ == 'C' ? 2.0 * at_ - control_ : at_;
    const Point mirrored_quadratic = last_kind_ == 'Q' ? 2.0 * at_ - control_ : at_;
    last_kind_ = 0;
    Point first{0, 0};
    Point second{0, 0};
    Point end{0, 0};
    switch (kind) {
      case 'M':
        if (!ReadPoint(end)) {
          return false;
        }
        result_.lines.push_back({{end}, false});
        at_ = end;
        start_ = end;
        return true;
      case 'Z':
        points();
        result_.lines.back().is_closed = true;
        at_ = start_;
        return true;
      case 'L':
        if (!ReadPoint(end)) {
          return false;
        }
        LineTo(end);
        return true;
      case 'H':
      case 'V': {
        const auto number = scanner_.Number();
        if (!number) {
          return false;
        }
        LineTo(kind == 'H' ? Point{base_.x + *number, at_.y} : Point{at_.x, base_.y + *number});
        return true;
      }
      case 'C':
      case 'S':
        first = mirrored_cubic;
        if ((kind == 'C' && !ReadPoint(first)) || !ReadPoint(second) || !ReadPoint(end)) {
          return false;
        }
        CurveTo(first, second, end);
        control_ = second;
        last_kind_ = 'C';
        return true;
      case 'Q':
      case 'T':
        first = mirrored_quadratic;
        if ((kind == 'Q' && !ReadPoint(first)) || !ReadPoint(end)) {
          return false;
        }
        QuadraticTo(first, end);
        control_ = first;
        last_kind_ = 'Q';
        return true;
      case 'A':
        return ReadArc();
      default:
        return false;
    }
  }

  bool ReadArc() {
    const auto radius_x = scanner_.Number();
    const auto radius_y = scanner_.Number();
    const auto degrees = scanner_.Number();
    const auto is_large = scanner_.Flag();
    const auto is_sweeping = scanner_.Flag();
    Point end{0, 0};
    if (!radius_x || !radius_y || !degrees || !is_large || !is_sweeping || !ReadPoint(end)) {
      return false;
    }
    AppendArc(points(), {*radius_x, *radius_y}, *degrees, *is_large, *is_sweeping, end, tolerance_);
    at_ = end;
    return true;
  }

  Scanner scanner_;
  double tolerance_;
  ParsedPath result_;
  Point at_{0, 0};
  Point start_{0, 0};
  Point base_{0, 0};
  Point control_{0, 0};  // The last one of the curve before.
  char last_kind_ = 0;   // 'C' or 'Q' after such a curve.
};

}  // namespace

double Transform::Scale() const {
  // The larger singular value.
  const double sum = std::hypot(a + d, b - c);
  const double difference = std::hypot(a - d, b + c);
  return (sum + difference) / 2;
}

Transform operator*(const Transform& first, const Transform& second) {
  const Point origin = first({second.e, second.f});
  return {.a = first.a * second.a + first.c * second.b,
          .b = first.b * second.a + first.d * second.b,
          .c = first.a * second.c + first.c * second.d,
          .d = first.b * second.c + first.d * second.d,
          .e = origin.x,
          .f = origin.y};
}

void Scanner::SkipSpace() {
  const std::size_t start = text_.find_first_not_of(" \t\r\n\f,");
  text_.remove_prefix(std::min(start, text_.size()));
}

bool Scanner::IsAtEnd() {
  SkipSpace();
  return text_.empty();
}

std::optional<double> Scanner::Number() {
  SkipSpace();
  std::string_view digits = text_;
  if (digits.starts_with('+')) {
    digits.remove_prefix(1);
  }
  const std::size_t start = digits.starts_with('-') ? 1 : 0;
  // Otherwise "inf" would be a number.
  if (digits.size() <= start || IsLetter(digits[start])) {
    return std::nullopt;
  }
  double value = 0;
  const char* const last = digits.data() + digits.size();
  const auto [end, error] = fast_float::from_chars(digits.data(), last, value);
  if (error != std::errc() || !std::isfinite(value)) {
    return std::nullopt;
  }
  text_ = digits.substr(static_cast<std::size_t>(end - digits.data()));
  return value;
}

std::optional<bool> Scanner::Flag() {
  SkipSpace();
  if (!text_.starts_with('0') && !text_.starts_with('1')) {
    return std::nullopt;
  }
  const bool value = text_.front() == '1';
  text_.remove_prefix(1);
  return value;
}

char Scanner::Letter() {
  SkipSpace();
  if (text_.empty() || !IsLetter(text_.front())) {
    return 0;
  }
  const char letter = text_.front();
  text_.remove_prefix(1);
  return letter;
}

std::string_view Scanner::Word() {
  SkipSpace();
  const auto end = std::ranges::find_if_not(text_, IsLetter);
  const std::string_view word = text_.substr(0, static_cast<std::size_t>(end - text_.begin()));
  text_.remove_prefix(word.size());
  return word;
}

bool Scanner::Skip(char wanted) {
  SkipSpace();
  if (!text_.starts_with(wanted)) {
    return false;
  }
  text_.remove_prefix(1);
  return true;
}

ParsedPath ParsePath(std::string_view text, double tolerance) {
  return PathReader(text, tolerance).Read();
}

Line Ellipse(Point center, Point radius, double tolerance) {
  Line line{{center + Point{radius.x, 0}}, true};
  AppendArc(line.points, radius, 0, false, true, center - Point{radius.x, 0}, tolerance);
  AppendArc(line.points, radius, 0, false, true, center + Point{radius.x, 0}, tolerance);
  line.points.pop_back();
  return line;
}

Line RoundedBox(Point corner, Point size, Point radius, double tolerance) {
  radius = {std::clamp(radius.x, 0.0, size.x / 2), std::clamp(radius.y, 0.0, size.y / 2)};
  const Point end = corner + size;
  if (radius.x == 0 || radius.y == 0) {
    return {{corner, {end.x, corner.y}, end, {corner.x, end.y}}, true};
  }
  Line line{{{corner.x + radius.x, corner.y}}, true};
  std::vector<Point>& points = line.points;
  points.push_back({end.x - radius.x, corner.y});
  AppendArc(points, radius, 0, false, true, {end.x, corner.y + radius.y}, tolerance);
  points.push_back({end.x, end.y - radius.y});
  AppendArc(points, radius, 0, false, true, {end.x - radius.x, end.y}, tolerance);
  points.push_back({corner.x + radius.x, end.y});
  AppendArc(points, radius, 0, false, true, {corner.x, end.y - radius.y}, tolerance);
  points.push_back({corner.x, corner.y + radius.y});
  AppendArc(points, radius, 0, false, true, points.front(), tolerance);
  points.pop_back();
  return line;
}

std::optional<Transform> ParseTransform(std::string_view text) {
  Scanner scanner(text);
  Transform result;
  while (!scanner.IsAtEnd()) {
    const std::string_view name = scanner.Word();
    std::vector<double> values;
    if (!scanner.Skip('(')) {
      return std::nullopt;
    }
    while (const auto number = scanner.Number()) {
      values.push_back(*number);
    }
    if (!scanner.Skip(')') || values.empty()) {
      return std::nullopt;
    }
    const double angle = values[0] * kPi / 180;
    if (name == "matrix" && values.size() == 6) {
      result = result * Transform{values[0], values[1], values[2], values[3], values[4], values[5]};
    } else if (name == "translate" && values.size() <= 2) {
      result = result * Transform{.e = values[0], .f = values.size() > 1 ? values[1] : 0};
    } else if (name == "scale" && values.size() <= 2) {
      result = result * Transform{.a = values[0], .d = values.back()};
    } else if (name == "rotate" && (values.size() == 1 || values.size() == 3)) {
      const Point center = values.size() == 3 ? Point{values[1], values[2]} : Point{0, 0};
      const double cosine = std::cos(angle);
      const double sine = std::sin(angle);
      result = result * Transform{.e = center.x, .f = center.y} *
               Transform{.a = cosine, .b = sine, .c = -sine, .d = cosine} *
               Transform{.e = -center.x, .f = -center.y};
    } else if (name == "skewX" && values.size() == 1) {
      result = result * Transform{.c = std::tan(angle)};
    } else if (name == "skewY" && values.size() == 1) {
      result = result * Transform{.b = std::tan(angle)};
    } else {
      return std::nullopt;
    }
  }
  return result;
}

}  // namespace mulciber_svg
