#ifndef MULCIBER_UI_TEXT_OUTLINES_H_
#define MULCIBER_UI_TEXT_OUTLINES_H_

#include <QString>
#include <QStringList>

#include "core/geometry/text_shape.h"

namespace mulciber {

// The names of the fonts on this computer whose letters have outlines.
[[nodiscard]] const QStringList& TextFonts();

// One for new text.
[[nodiscard]] QString UsualTextFont();

// Makes the glyphs and lines of `text` from its other settings, with the fonts of this computer.
// Returns the characters that no font can show as an outline, such as some emoji.
[[nodiscard]] QString MakeOutlines(TextShape& text);

}  // namespace mulciber

#endif  // MULCIBER_UI_TEXT_OUTLINES_H_
