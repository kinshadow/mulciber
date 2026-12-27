#include "plate_options.h"

#include <QVariantMap>
#include <algorithm>
#include <cstddef>
#include <utility>

#include "core/profile/settings.h"
#include "user_settings.h"

namespace mulciber {
namespace {

// Changes one of the settings for plates.
template <typename Change>
void ChangeSettings(Change change) {
  PlateSettings plates = UserSettings::Instance().settings().plates;
  change(plates);
  UserSettings::Instance().SetPlates(plates);
}

}  // namespace

PlateOptions::PlateOptions(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &PlateOptions::changed);
}

const PlateSettings& PlateOptions::settings() { return UserSettings::Instance().settings().plates; }

void PlateOptions::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &PlateOptions::changed);
  }
  emit documentChanged();
  emit changed();
}

const Bed& PlateOptions::bed() const {
  static const Bed usual;
  return document_ ? document_->scene()->bed : usual;
}

std::vector<NamedBed> PlateOptions::All() {
  std::vector<NamedBed> result = CommonBeds();
  for (const auto& [name, bed] : settings().own_beds) {
    result.push_back({name, bed});
  }
  return result;
}

QStringList PlateOptions::names() const {
  QStringList result;
  for (const NamedBed& entry : All()) {
    result.append(QString::fromStdString(entry.name));
  }
  return result;
}

int PlateOptions::current() const {
  const std::vector<NamedBed> all = All();
  // An own one is meant if there are two.
  for (std::size_t i = all.size(); i > 0; --i) {
    if (all[i - 1].bed == bed()) {
      return static_cast<int>(i) - 1;
    }
  }
  return -1;
}

bool PlateOptions::isOwn() const { return std::cmp_greater_equal(current(), CommonBeds().size()); }

QVariantList PlateOptions::blockedAreas() const {
  QVariantList result;
  for (const Bounds& area : bed().blocked) {
    result.append(QVariantMap{{"left", area.minimum.x},
                              {"front", area.minimum.y},
                              {"width", area.size().x},
                              {"depth", area.size().y}});
  }
  return result;
}

bool PlateOptions::isDefault() const { return bed() == settings().default_bed; }

bool PlateOptions::hasPrinter() const { return document_ && document_->PrinterBed(); }

bool PlateOptions::showsPrinter() const {
  return document_ && document_->PrinterBed() == std::optional(bed());
}

void PlateOptions::Use(const Bed& bed) {
  if (document_ && IsUsable(bed)) {
    document_->SetBed(bed);
  }
  // Also if nothing changed, so that fields show what is used.
  emit changed();
}

void PlateOptions::choose(int index) {
  const std::vector<NamedBed> all = All();
  if (index >= 0 && std::cmp_less(index, all.size())) {
    Use(all[static_cast<std::size_t>(index)].bed);
  }
}

void PlateOptions::setSize(double width, double depth, double height) {
  Bed changed = bed();
  changed.width_mm = width;
  changed.depth_mm = depth;
  changed.height_mm = height;
  Use(changed);
}

void PlateOptions::setRound(bool is_round) {
  Bed changed = bed();
  changed.is_round = is_round;
  Use(changed);
}

void PlateOptions::addArea() {
  constexpr double kSizeMm = 20;
  Bed changed = bed();
  changed.blocked.push_back({{0, 0, 0}, {kSizeMm, kSizeMm, 0}});
  Use(changed);
}

void PlateOptions::setArea(int index, double left, double front, double width, double depth) {
  Bed changed = bed();
  if (index < 0 || std::cmp_greater_equal(index, changed.blocked.size())) {
    return;
  }
  const double x = std::clamp(left, 0.0, changed.width_mm);
  const double y = std::clamp(front, 0.0, changed.depth_mm);
  changed.blocked[static_cast<std::size_t>(index)] = {
      {x, y, 0},
      {std::clamp(x + width, x, changed.width_mm), std::clamp(y + depth, y, changed.depth_mm), 0}};
  Use(changed);
}

void PlateOptions::removeArea(int index) {
  Bed changed = bed();
  if (index >= 0 && std::cmp_less(index, changed.blocked.size())) {
    changed.blocked.erase(changed.blocked.begin() + index);
    Use(changed);
  }
}

void PlateOptions::showPrinter() {
  if (const auto printer = document_ ? document_->PrinterBed() : std::nullopt) {
    Use(*printer);
  }
}

bool PlateOptions::saveAs(const QString& name) {
  constexpr std::size_t kMaxLength = 100;
  const std::string text = name.trimmed().toStdString();
  if (text.empty() || text.size() > kMaxLength ||
      std::ranges::find(CommonBeds(), text, &NamedBed::name) != CommonBeds().end()) {
    return false;
  }
  ChangeSettings(
      [&](PlateSettings& plates) { plates.own_beds.insert_or_assign(text, Bed(bed())); });
  return true;
}

void PlateOptions::removeOwn() {
  if (isOwn()) {
    const std::string name = All()[static_cast<std::size_t>(current())].name;
    ChangeSettings([&](PlateSettings& plates) { plates.own_beds.erase(name); });
  }
}

void PlateOptions::useAsDefault() {
  ChangeSettings([this](PlateSettings& plates) { plates.default_bed = bed(); });
}

void PlateOptions::setMargin(double value) {
  ChangeSettings([value](PlateSettings& plates) {
    plates.margin.mm = std::clamp(value, 0.0, kMaximumPlateDistance);
  });
}

void PlateOptions::setGap(double value) {
  ChangeSettings([value](PlateSettings& plates) {
    plates.gap.mm = std::clamp(value, 0.0, kMaximumPlateDistance);
  });
}

void PlateOptions::setAddsPlates(bool value) {
  ChangeSettings([value](PlateSettings& plates) { plates.add_plates = value; });
}

void PlateOptions::setShowsGrid(bool value) {
  ChangeSettings([value](PlateSettings& plates) { plates.show_grid = value; });
}

void PlateOptions::setGridStep(double value) {
  ChangeSettings([value](PlateSettings& plates) {
    plates.grid_step.mm = std::clamp(value, kMinimumGridStep, kMaximumGridStep);
  });
}

void PlateOptions::setShowsNames(bool value) {
  ChangeSettings([value](PlateSettings& plates) { plates.show_names = value; });
}

void PlateOptions::setShowsSize(bool value) {
  ChangeSettings([value](PlateSettings& plates) { plates.show_size = value; });
}

void PlateOptions::setShowsHeight(bool value) {
  ChangeSettings([value](PlateSettings& plates) { plates.show_height = value; });
}

void PlateOptions::setColor(const QColor& color) {
  if (color.isValid()) {
    ChangeSettings([&color](PlateSettings& plates) {
      plates.color.text = color.name(QColor::HexRgb).toStdString();
    });
  }
}

void PlateOptions::useUsualColor() {
  ChangeSettings([](PlateSettings& plates) { plates.color.text.clear(); });
}

}  // namespace mulciber
