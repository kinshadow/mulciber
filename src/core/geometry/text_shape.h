#ifndef MULCIBER_CORE_GEOMETRY_TEXT_SHAPE_H_
#define MULCIBER_CORE_GEOMETRY_TEXT_SHAPE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// Outlines are measured in heights of a capital letter. x goes to the right, and y goes up from the
// line that letters stand on.
struct OutlinePoint {
  double x = 0;
  double y = 0;

  friend bool operator==(const OutlinePoint&, const OutlinePoint&) = default;
};

// From the end of the one before: straight, or as a cubic Bézier curve with two control points.
struct OutlineStep {
  bool is_curve = false;
  OutlinePoint first_control = {};
  OutlinePoint second_control = {};
  OutlinePoint end = {};

  friend bool operator==(const OutlineStep&, const OutlineStep&) = default;
};

// Closed with a straight line where it doesn't end at its start.
struct OutlineLoop {
  OutlinePoint start;
  std::vector<OutlineStep> steps;

  friend bool operator==(const OutlineLoop&, const OutlineLoop&) = default;
};

// The shape of a letter. A point is inside if the loops go around it, in any direction. The loop
// around a hole goes the other way than the one outside. Empty for a space.
using Glyph = std::vector<OutlineLoop>;

struct PlacedGlyph {
  std::uint32_t glyph = 0;   // In TextShape::glyphs.
  std::uint32_t letter = 0;  // Which letter of the line it belongs to, counted from the left.
  OutlinePoint place;

  friend bool operator==(const PlacedGlyph&, const PlacedGlyph&) = default;
};

struct TextLine {
  std::vector<PlacedGlyph> glyphs;
  std::uint32_t letters = 0;
  double width = 0;

  friend bool operator==(const TextLine&, const TextLine&) = default;
};

enum class TextUse {
  kLying,     // On z = 0, to be read from above.
  kStanding,  // On z = 0, to be read from the front.
  kRaised,    // On a face at z = 0, and a little into it.
  kCut,       // From a face at z = 0 down, and a little over it.
};

enum class TextAlign { kLeft, kMiddle, kRight };

// Text as a solid, with everything that is needed to change it. The outlines are kept, so that it
// looks the same where the font is missing (ME7).
struct TextShape {
  std::string text;  // UTF-8, with '\n' between lines.
  std::string font;  // The name of the family.
  bool is_bold = false;
  bool is_italic = false;
  TextUse use = TextUse::kLying;
  TextAlign align = TextAlign::kMiddle;
  double height_mm = 10;  // Of a capital letter.
  double depth_mm = 3;
  double letter_gap = 0;     // More space between letters, in heights of a capital letter.
  double line_distance = 1;  // 1 is what the font wants.

  // Made from the text and the font.
  std::vector<Glyph> glyphs = {};
  std::vector<TextLine> lines = {};
  double line_height = 1.6;  // From line to line, in heights of a capital letter.

  friend bool operator==(const TextShape&, const TextShape&) = default;
};

// The nearest settings that can be used. All numbers must be finite.
[[nodiscard]] TextShape Corrected(TextShape text);

// False if a number is not finite or too large, a glyph is missing, or Corrected() would change
// something.
[[nodiscard]] bool IsValid(const TextShape& text);

// A solid with the middle of the text on the z axis, or its left or right end, as it is aligned.
// Null if there is nothing to see, as with only spaces. Needs a valid text. Letters that overlap
// become one.
[[nodiscard]] MeshPtr MakeText(const TextShape& text);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_TEXT_SHAPE_H_
