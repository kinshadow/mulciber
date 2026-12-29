#include "color_presets.h"

#include <QCoreApplication>
#include <array>

namespace mulciber {
namespace {

struct NamedColor {
  QRgb color;
  const char* name;
};
constexpr std::array kUsual = {
    NamedColor{0xffd32f2f, QT_TRANSLATE_NOOP("Colors", "Red")},
    NamedColor{0xfff57c00, QT_TRANSLATE_NOOP("Colors", "Orange")},
    NamedColor{0xfffdd835, QT_TRANSLATE_NOOP("Colors", "Yellow")},
    NamedColor{0xff388e3c, QT_TRANSLATE_NOOP("Colors", "Green")},
    NamedColor{0xff1976d2, QT_TRANSLATE_NOOP("Colors", "Blue")},
    NamedColor{0xff7b1fa2, QT_TRANSLATE_NOOP("Colors", "Purple")},
    NamedColor{0xff795548, QT_TRANSLATE_NOOP("Colors", "Brown")},
    NamedColor{0xff202020, QT_TRANSLATE_NOOP("Colors", "Black")},
    NamedColor{0xff9e9e9e, QT_TRANSLATE_NOOP("Colors", "Gray")},
    NamedColor{0xffffffff, QT_TRANSLATE_NOOP("Colors", "White")},
};

QString Translated(const char* text) { return QCoreApplication::translate("Colors", text); }

}  // namespace

QList<ColorPreset> ColorPresets() {
  ColorPreset usual{Translated(QT_TRANSLATE_NOOP("Colors", "Usual")), {}};
  for (const NamedColor& item : kUsual) {
    usual.colors.push_back(QColor(item.color));
  }
  return {usual,
          {Translated(QT_TRANSLATE_NOOP("Colors", "Pastel")),
           {QColor(0xf4a6a6), QColor(0xf9c99b), QColor(0xfbeea0), QColor(0xb2dfb0),
            QColor(0xa7d8de), QColor(0xa9c7f0), QColor(0xcdb4e6), QColor(0xf5bfdc)}},
          {Translated(QT_TRANSLATE_NOOP("Colors", "Earth")),
           {QColor(0x3e2a1e), QColor(0x7a4b2a), QColor(0xb5763e), QColor(0xe0c097),
            QColor(0x5b6b34), QColor(0x2f4a36), QColor(0xa3402a), QColor(0x7d7a70)}},
          {Translated(QT_TRANSLATE_NOOP("Colors", "Grays")),
           {QColor(0x101010), QColor(0x3c3c3c), QColor(0x686868), QColor(0x949494),
            QColor(0xc4c4c4), QColor(0xffffff)}}};
}

QString NameOf(const QColor& color) {
  for (const NamedColor& item : kUsual) {
    if (item.color == color.rgb()) {
      return Translated(item.name);
    }
  }
  return color.name(QColor::HexRgb).toUpper();
}

}  // namespace mulciber
