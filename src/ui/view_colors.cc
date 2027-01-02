#include "view_colors.h"

#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QJSEngine>
#include <QPalette>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

#include "user_settings.h"

namespace mulciber {
namespace {

QColor Mixed(const QColor& front, const QColor& back, float part) {
  const auto mix = [part](float a, float b) { return a * part + b * (1 - part); };
  return QColor::fromRgbF(mix(front.redF(), back.redF()), mix(front.greenF(), back.greenF()),
                          mix(front.blueF(), back.blueF()));
}

const ViewColorSettings& Own() { return UserSettings::Instance().settings().view_colors; }

const ForEachViewColor<CustomColor>& OwnNow() {
  return ViewColors::isDark() ? Own().dark : Own().light;
}

QColor Usual(ViewColor color) {
  const QPalette palette = QGuiApplication::palette();
  switch (color) {
    case ViewColor::kSelection:
      return palette.color(QPalette::Highlight);
    case ViewColor::kObject:
      return {0xe0, 0x8a, 0x3c};
    case ViewColor::kUnpainted:
      return {0xc8, 0xc8, 0xc8};
    case ViewColor::kBackground:
      return palette.color(QPalette::Window);
    case ViewColor::kGrid:
      return Mixed(ViewColors::Instance().ink(), ViewColors::Of(ViewColor::kBackground), 0.35F);
    case ViewColor::kXAxis:
      return {0xd3, 0x2f, 0x2f};
    case ViewColor::kYAxis:
      return {0x2e, 0x8b, 0x30};
    case ViewColor::kZAxis:
      return {0x2f, 0x6f, 0xd8};
    case ViewColor::kCut:
    case ViewColor::kHole:
    case ViewColor::kSharedEdge:
      return {0xc0, 0, 0xc0};
    case ViewColor::kOverhang:
      return {0xd8, 0x1b, 0x60};
    case ViewColor::kOpening:
      return {0xe0, 0, 0};
    case ViewColor::kCrossing:
      return {0, 0xa8, 0xa8};
    case ViewColor::kRepaired:
      return {0x1e, 0x9e, 0x3a};
  }
  return {};
}

Color ToColor(const QColor& color) {
  return {static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
          static_cast<std::uint8_t>(color.blue())};
}

void Store(int index, const CustomColor& color) {
  if (index < 0 || index >= static_cast<int>(kViewColorCount)) {
    return;
  }
  ViewColorSettings colors = Own();
  (ViewColors::isDark() ? colors.dark : colors.light).at(static_cast<std::size_t>(index)) = color;
  UserSettings::Instance().SetViewColors(colors);
}

}  // namespace

ViewColors::ViewColors(QObject* parent) : QObject(parent), shown_(Own()) {
  connect(&UserSettings::Instance(), &UserSettings::changed, this, [this] {
    if (Own() != shown_) {
      shown_ = Own();
      emit changed();
    }
  });
  QCoreApplication::instance()->installEventFilter(this);
}

ViewColors& ViewColors::Instance() {
  static auto* const instance = new ViewColors(QCoreApplication::instance());
  return *instance;
}

ViewColors* ViewColors::create(QQmlEngine* /*engine*/, QJSEngine* /*script_engine*/) {
  ViewColors* const instance = &Instance();
  QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
  return instance;
}

bool ViewColors::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::ApplicationPaletteChange &&
      watched == QCoreApplication::instance()) {
    emit changed();
  }
  return QObject::eventFilter(watched, event);
}

bool ViewColors::isDark() {
  return QGuiApplication::palette().color(QPalette::Window).lightnessF() < 0.5F;
}

QColor ViewColors::Of(ViewColor color) {
  const std::string& own = OwnNow().at(static_cast<std::size_t>(color)).text;
  return own.empty() ? Usual(color) : QColor(QString::fromStdString(own));
}

QColor ViewColors::ink() const {
  // That of the system may not be readable on another background.
  if (OwnNow().at(static_cast<std::size_t>(ViewColor::kBackground)).text.empty()) {
    return QGuiApplication::palette().color(QPalette::WindowText);
  }
  return IsLight(ToColor(background())) ? Qt::black : Qt::white;
}

QString ViewColors::NameOf(ViewColor color) {
  switch (color) {
    case ViewColor::kSelection:
      return tr("What is selected");
    case ViewColor::kObject:
      return tr("Objects without a color");
    case ViewColor::kUnpainted:
      return tr("Where nothing is painted");
    case ViewColor::kBackground:
      return tr("Background");
    case ViewColor::kGrid:
      return tr("Grid");
    case ViewColor::kXAxis:
      return tr("X axis");
    case ViewColor::kYAxis:
      return tr("Y axis");
    case ViewColor::kZAxis:
      return tr("Z axis");
    case ViewColor::kCut:
      return tr("Outlines of cuts");
    case ViewColor::kHole:
      return tr("Holes that aren't cut yet");
    case ViewColor::kOverhang:
      return tr("Overhangs and thin walls");
    case ViewColor::kOpening:
      return tr("Faults: openings");
    case ViewColor::kSharedEdge:
      return tr("Faults: edges with many faces");
    case ViewColor::kCrossing:
      return tr("Faults: crossing surfaces");
    case ViewColor::kRepaired:
      return tr("What a repair changes");
  }
  return {};
}

QList<ViewColorItem> ViewColors::items() const {
  ForEachViewColor<Color> colors;
  for (std::size_t i = 0; i < kViewColorCount; ++i) {
    colors.at(i) = ToColor(Of(static_cast<ViewColor>(i)));
  }
  QList<ViewColorItem> result;
  for (std::size_t i = 0; i < kViewColorCount; ++i) {
    const auto color = static_cast<ViewColor>(i);
    ViewColorItem item{NameOf(color), Of(color), !OwnNow().at(i).text.empty(), {}};
    if (const auto ground = HiddenOn(color, colors)) {
      item.warning = *ground == ViewColor::kBackground
                         ? tr("Hard to see on the background")
                         : tr("Hard to see on objects without a color");
    }
    result.append(item);
  }
  return result;
}

bool ViewColors::hasOwn() { return Own() != ViewColorSettings{}; }

QStringList ViewColors::sets() {
  return {tr("Without Red and Green"), tr("Without Blue and Yellow")};
}

void ViewColors::change(int index, const QColor& color) {
  if (color.isValid()) {
    Store(index, {color.name(QColor::HexRgb).toStdString()});
  }
}

void ViewColors::reset(int index) { Store(index, {}); }

void ViewColors::resetAll() { UserSettings::Instance().SetViewColors({}); }

void ViewColors::useSet(int index) {
  if (index < 0 || index >= sets().size()) {
    return;
  }
  const auto to_custom = [index](bool dark) {
    ForEachViewColor<CustomColor> result;
    std::ranges::transform(
        ColorsOf(static_cast<ViewColorSet>(index), dark), result.begin(), [](const Color& color) {
          return CustomColor{
              QColor(color.red, color.green, color.blue).name(QColor::HexRgb).toStdString()};
        });
    return result;
  };
  UserSettings::Instance().SetViewColors({.light = to_custom(false), .dark = to_custom(true)});
}

}  // namespace mulciber
