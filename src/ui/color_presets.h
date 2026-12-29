#ifndef MULCIBER_UI_COLOR_PRESETS_H_
#define MULCIBER_UI_COLOR_PRESETS_H_

#include <QColor>
#include <QList>
#include <QString>

namespace mulciber {

// A list of colors that comes with the app.
struct ColorPreset {
  QString name;
  QList<QColor> colors;
};

// The first one is what a new user has.
QList<ColorPreset> ColorPresets();

// Such as "Red" for a color of the first preset, and "#1A2B3C" for others.
QString NameOf(const QColor& color);

}  // namespace mulciber

#endif  // MULCIBER_UI_COLOR_PRESETS_H_
