#include "text_outlines.h"

#include <QChar>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGlyphRun>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QRawFont>
#include <QTextLayout>
#include <QTextLine>
#include <QTextOption>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace mulciber {
namespace {

// So few digits that files stay small, and that reading them gives back the same.
double Rounded(double value) {
  constexpr double kSteps = 1e5;
  return std::round(value * kSteps) / kSteps + 0.0;  // Without a negative 0.
}

Glyph ToGlyph(const QPainterPath& path, double scale) {
  const auto point = [&path, scale](int number) {
    const QPainterPath::Element element = path.elementAt(number);
    return OutlinePoint{Rounded(element.x * scale), Rounded(-element.y * scale)};
  };
  Glyph result;
  for (int i = 0; i < path.elementCount(); ++i) {
    const QPainterPath::ElementType type = path.elementAt(i).type;
    if (type == QPainterPath::MoveToElement) {
      result.push_back({point(i), {}});
    } else if (type == QPainterPath::LineToElement) {
      result.back().steps.push_back({.end = point(i)});
    } else if (type == QPainterPath::CurveToElement) {
      result.back().steps.push_back({true, point(i), point(i + 1), point(i + 2)});
      i += 2;
    }
  }
  return result;
}

// Takes each glyph of each font only once.
class GlyphList {
 public:
  GlyphList(std::vector<Glyph>& glyphs, double scale) : glyphs_(glyphs), scale_(scale) {}

  std::uint32_t Add(const QRawFont& font, std::uint32_t index) {
    const auto known = std::ranges::find(fonts_, font);
    const auto number = static_cast<std::size_t>(known - fonts_.begin());
    if (known == fonts_.end()) {
      fonts_.push_back(font);
    }
    const auto [place, is_new] =
        places_.try_emplace({number, index}, static_cast<std::uint32_t>(glyphs_.size()));
    if (is_new) {
      glyphs_.push_back(ToGlyph(font.pathForGlyph(index), scale_));
    }
    return place->second;
  }

 private:
  std::vector<Glyph>& glyphs_;
  double scale_;
  std::vector<QRawFont> fonts_;
  std::map<std::pair<std::size_t, std::uint32_t>, std::uint32_t> places_;
};

QString CharacterAt(const QString& text, qsizetype place) {
  const bool is_pair = text.at(place).isHighSurrogate() && place + 1 < text.size();
  return text.mid(place, is_pair ? 2 : 1);
}

}  // namespace

const QStringList& TextFonts() {
  static const QStringList fonts = [] {
    QStringList result;
    for (const QString& family : QFontDatabase::families()) {
      if (!QFontDatabase::isPrivateFamily(family) && QFontDatabase::isSmoothlyScalable(family)) {
        result.append(family);
      }
    }
    return result;
  }();
  return fonts;
}

QString UsualTextFont() {
  const QString family = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
  for (const QString& wanted : {family, QStringLiteral("Arial"), QStringLiteral("Helvetica"),
                                QStringLiteral("DejaVu Sans")}) {
    if (TextFonts().contains(wanted)) {
      return wanted;
    }
  }
  return TextFonts().isEmpty() ? family : TextFonts().front();
}

QString MakeOutlines(TextShape& text) {
  // Large, so that fonts don't round their outlines to a coarse grid.
  constexpr int kPixels = 1000;
  QFont font(QString::fromStdString(text.font));
  font.setPixelSize(kPixels);
  font.setBold(text.is_bold);
  font.setItalic(text.is_italic);
  font.setHintingPreference(QFont::PreferNoHinting);
  font.setStyleStrategy(QFont::PreferOutline);
  const QFontMetricsF metrics(font);
  constexpr double kUsualHeight = 0.7 * kPixels;
  const double capital = metrics.capHeight() > 0 ? metrics.capHeight() : kUsualHeight;
  const double scale = 1 / capital;
  text.glyphs.clear();
  text.lines.clear();
  text.line_height = Rounded(std::clamp(metrics.lineSpacing() * scale, 0.5, 10.0));

  QString missing;
  GlyphList glyphs(text.glyphs, scale);
  QTextOption option;
  option.setWrapMode(QTextOption::NoWrap);
  option.setUseDesignMetrics(true);
  for (const QString& words : QString::fromStdString(text.text).split(u'\n')) {
    TextLine& to = text.lines.emplace_back();
    QTextLayout layout(words, font);
    layout.setTextOption(option);
    layout.beginLayout();
    const QTextLine line = layout.createLine();
    layout.endLayout();
    if (!line.isValid()) {
      continue;
    }
    struct Shown {
      QPointF place;
      std::uint32_t glyph = 0;
      qsizetype character = 0;
    };
    std::vector<Shown> all;
    const auto runs =
        layout.glyphRuns(-1, -1,
                         QTextLayout::RetrieveGlyphIndexes | QTextLayout::RetrieveGlyphPositions |
                             QTextLayout::RetrieveStringIndexes);
    for (const QGlyphRun& run : runs) {
      const QList<quint32> indexes = run.glyphIndexes();
      const QList<QPointF> places = run.positions();
      const QList<qsizetype> characters = run.stringIndexes();
      const QRawFont raw = run.rawFont();
      for (qsizetype i = 0; i < std::min({indexes.size(), places.size(), characters.size()}); ++i) {
        const qsizetype character = std::clamp<qsizetype>(characters[i], 0, words.size() - 1);
        const std::uint32_t glyph = glyphs.Add(raw, indexes[i]);
        // Number 0 is what a font shows for letters that it doesn't have.
        if ((indexes[i] == 0 || text.glyphs[glyph].empty()) && !words.at(character).isSpace() &&
            words.at(character).category() != QChar::Other_Format) {
          const QString shown = CharacterAt(words, character);
          if (!missing.contains(shown)) {
            missing += shown;
          }
          continue;
        }
        all.push_back({places[i], glyph, character});
      }
    }
    std::ranges::stable_sort(all, {}, [](const Shown& shown) { return shown.place.x(); });
    const double left = all.empty() ? 0 : line.naturalTextRect().left();
    const double base = line.y() + line.ascent();
    std::optional<qsizetype> last;
    for (const Shown& shown : all) {
      if (last != shown.character) {
        ++to.letters;
        last = shown.character;
      }
      to.glyphs.push_back(
          {shown.glyph,
           to.letters - 1,
           {Rounded((shown.place.x() - left) * scale), Rounded((base - shown.place.y()) * scale)}});
    }
    to.width = Rounded(std::max(line.naturalTextWidth(), 0.0) * scale);
  }
  return missing;
}

}  // namespace mulciber
