#include "color_tool.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "color_presets.h"
#include "core/document/palette.h"
#include "core/document/part_edit.h"
#include "user_settings.h"

namespace mulciber {
namespace {

Color ToColor(const QColor& color) {
  return {static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
          static_cast<std::uint8_t>(color.blue()), 255};
}

QColor ToQColor(const Color& color) { return {color.red, color.green, color.blue}; }

}  // namespace

ColorTool::ColorTool(QObject* parent) : QObject(parent) {
  UpdateColors();
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &ColorTool::UpdateColors);
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
    if (stroke_ && UseWaitingSpots(*stroke_) && finishes_stroke_) {
      FinishStroke();
    }
    UpdateArea();
    emit changed();
  });
}

void ColorTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, [this] {
      UpdateColors();
      if (is_active_) {
        features_.KeepOnly(*document_->scene());
        Forget();
        emit changed();
      }
    });
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  UpdateColors();
  emit documentChanged();
}

void ColorTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  is_sampling_ = false;
  features_.Clear();
  Forget();
  emit changed();
}

void ColorTool::Forget() {
  hovered_hit_.reset();
  waiting_click_.reset();
  hovered_area_.reset();
  area_hit_.reset();
  stroke_.reset();
  finishes_stroke_ = false;
  problem_.clear();
}

void ColorTool::UpdateColors() {
  QList<ColorItem> colors;
  // A palette only has what was used, which isn't what the user wants to choose from.
  const std::vector<Color> filaments = document_ && !document_->scene()->has_palette
                                           ? document_->scene()->filaments
                                           : std::vector<Color>();
  has_filaments_ = !filaments.empty();
  if (has_filaments_) {
    colors.push_back({tr("Remove painting"), Qt::transparent});
    for (const Color& color : filaments) {
      colors.push_back({tr("Filament %1").arg(colors.size()), ToQColor(color)});
    }
  } else {
    colors.push_back({tr("Remove color"), Qt::transparent});
    for (const QColor& color : OwnColors()) {
      colors.push_back({NameOf(color), color});
    }
    const auto is_own = [this](const ColorItem& item) { return item.color == own_color_; };
    if (own_color_ && std::ranges::none_of(colors, is_own)) {
      colors.push_back({tr("Your color: %1").arg(NameOf(*own_color_)), *own_color_});
    }
  }
  const auto is_same = [](const ColorItem& a, const ColorItem& b) {
    return a.name == b.name && a.color == b.color;
  };
  if (!std::ranges::equal(colors, colors_, is_same)) {
    // If others came or went, the same color stays chosen.
    const bool can_move = !has_filaments_ && current_ > 0 && colors.size() != colors_.size();
    const QColor chosen = current_ < colors_.size() ? colors_[current_].color : QColor();
    colors_ = std::move(colors);
    if (can_move) {
      current_ = IndexOf(chosen).value_or(current_);
    }
    if (current_ >= colors_.size()) {
      current_ = 1;
    }
    emit colorsChanged();
    emit changed();
  }
}

void ColorTool::setCurrent(int index) {
  if (index != current_ && index >= 0 && index < colors_.size()) {
    current_ = index;
    problem_.clear();
    emit changed();
  }
}

void ColorTool::chooseColor(const QColor& color) {
  if (has_filaments_ || !color.isValid()) {
    return;
  }
  own_color_ = ToQColor(ToColor(color));
  UpdateColors();
  setCurrent(IndexOf(*own_color_).value_or(1));
}

void ColorTool::setSampling(bool sampling) {
  if (is_active_ && sampling != is_sampling_) {
    is_sampling_ = sampling;
    problem_.clear();
    waiting_click_.reset();
    UpdateArea();
    emit changed();
  }
}

std::optional<int> ColorTool::IndexOf(const QColor& color) const {
  // Never the first, which only takes colors away.
  for (int i = 1; i < colors_.size(); ++i) {
    if (colors_[i].color == color) {
      return i;
    }
  }
  return std::nullopt;
}

std::variant<int, QColor> ColorTool::ColorOf(const PickHit& hit) const {
  const ColorChoice choice =
      ColorAt(*document_->scene(), hit.instance, hit.part, hit.triangle, hit.point);
  if (const auto* const filament = std::get_if<std::size_t>(&choice)) {
    return static_cast<int>(*filament) + 1;
  }
  const auto* const color = std::get_if<Color>(&choice);
  if (color == nullptr) {
    return has_filaments_ ? 1 : 0;  // What nobody chose is printed with the first filament.
  }
  const QColor found = ToQColor(*color);
  const std::optional<int> index = IndexOf(found);
  return index ? std::variant<int, QColor>(*index) : found;
}

QString ColorTool::sample() const {
  if (!is_active_ || !is_sampling_ || !hovered_hit_ || !document_) {
    return {};
  }
  const std::variant<int, QColor> found = ColorOf(*hovered_hit_);
  if (const auto* const index = std::get_if<int>(&found)) {
    return *index == 0 ? tr("No color of its own") : colors_[*index].name;
  }
  return NameOf(std::get<QColor>(found));
}

void ColorTool::Sample(const PickHit& hit) {
  const std::variant<int, QColor> found = ColorOf(hit);
  const auto* const index = std::get_if<int>(&found);
  if (index != nullptr && *index == 0) {
    problem_ = tr("That has no color of its own.");
    return;
  }
  if (index == nullptr && has_filaments_) {
    problem_ = tr("That color isn't one of the filaments.");
    return;
  }
  is_sampling_ = false;
  if (index != nullptr) {
    setCurrent(*index);
  } else {
    chooseColor(std::get<QColor>(found));
  }
}

QStringList ColorTool::presets() {
  QStringList names;
  for (const ColorPreset& preset : ColorPresets()) {
    names.push_back(preset.name);
  }
  return names;
}

QList<QColor> ColorTool::OwnColors() const {
  QList<QColor> result;
  for (const std::string& color : UserSettings::Instance().settings().colors.colors) {
    result.push_back(QColor(QString::fromStdString(color)));
  }
  return result.empty() ? ColorPresets().front().colors : result;
}

void ColorTool::SetOwnColors(const QList<QColor>& colors) {
  ColorList list;
  // The usual ones aren't stored, so that a later version can have better ones.
  if (colors != ColorPresets().front().colors) {
    for (const QColor& color : colors) {
      list.colors.push_back(color.name(QColor::HexRgb).toStdString());
    }
  }
  UserSettings::Instance().SetColors(list);
}

void ColorTool::SetFilaments(const std::vector<Color>& filaments) {
  Scene scene = *document_->scene();
  if (scene.filaments != filaments) {
    scene.filaments = filaments;
    document_->CommitPreview(tr("Change Filament Colors"), scene);
  }
}

bool ColorTool::canAdd() const {
  return !has_filaments_ && OwnColors().size() < static_cast<qsizetype>(kMaximumColors);
}

bool ColorTool::canRemove() const { return !has_filaments_ && OwnColors().size() > 1; }

bool ColorTool::canRestore() const {
  if (!has_filaments_) {
    return false;
  }
  const std::vector<Color> saved = document_->SavedFilaments();
  return saved.size() == document_->scene()->filaments.size() &&
         saved != document_->scene()->filaments;
}

void ColorTool::changeColor(int index, const QColor& color) {
  if (index < 1 || !color.isValid()) {
    return;
  }
  const auto place = static_cast<std::size_t>(index - 1);
  if (has_filaments_) {
    std::vector<Color> filaments = document_->scene()->filaments;
    if (place < filaments.size()) {
      filaments[place] = ToColor(color);
      SetFilaments(filaments);
    }
    return;
  }
  QList<QColor> colors = OwnColors();
  if (index <= colors.size()) {
    colors[index - 1] = ToQColor(ToColor(color));
    SetOwnColors(colors);
  } else if (index < colors_.size()) {
    own_color_ = ToQColor(ToColor(color));
    UpdateColors();
  }
}

int ColorTool::addColor(const QColor& color) {
  if (!canAdd() || !color.isValid()) {
    return current_;
  }
  const QColor added = ToQColor(ToColor(color));
  if (!OwnColors().contains(added)) {
    SetOwnColors(OwnColors() << added);
  }
  return IndexOf(added).value_or(current_);
}

void ColorTool::removeColor(int index) {
  QList<QColor> colors = OwnColors();
  if (canRemove() && index >= 1 && index <= colors.size()) {
    colors.removeAt(index - 1);
    SetOwnColors(colors);
  } else if (!has_filaments_ && index > colors.size()) {
    own_color_.reset();
    UpdateColors();
  }
}

void ColorTool::usePreset(int preset) {
  const QList<ColorPreset> all = ColorPresets();
  if (preset < 0 || preset >= all.size()) {
    return;
  }
  const QList<QColor>& colors = all[preset].colors;
  if (!has_filaments_) {
    SetOwnColors(colors);
    return;
  }
  std::vector<Color> filaments = document_->scene()->filaments;
  const std::size_t count = std::min(filaments.size(), static_cast<std::size_t>(colors.size()));
  std::transform(colors.begin(), colors.begin() + static_cast<qsizetype>(count), filaments.begin(),
                 ToColor);
  SetFilaments(filaments);
}

void ColorTool::restoreColors() {
  if (canRestore()) {
    SetFilaments(document_->SavedFilaments());
  }
}

void ColorTool::setTarget(int target) {
  const auto chosen = static_cast<Target>(target);
  if (chosen != target_ && target >= 0 && target <= static_cast<int>(Target::Brush)) {
    target_ = chosen;
    Forget();
    emit changed();
  }
}

void ColorTool::setAngle(double degrees) {
  if (!std::isfinite(degrees)) {
    return;
  }
  const double angle = std::clamp(degrees, 0.0, 180.0);
  if (angle != angle_) {
    angle_ = angle;
    Forget();
    emit changed();
  }
}

void ColorTool::setBrushSize(double millimeters) {
  if (!std::isfinite(millimeters)) {
    return;
  }
  const double size = std::clamp(millimeters, 0.2, 200.0);
  if (size != brush_size_) {
    brush_size_ = size;
    emit changed();
  }
}

void ColorTool::setKeepsPainting(bool keeps) {
  if (keeps != keeps_painting_) {
    keeps_painting_ = keeps;
    problem_.clear();
    emit changed();
  }
}

ColorChoice ColorTool::ChoiceAt(int index) const {
  if (index == 0) {
    return NoColor{};
  }
  if (has_filaments_) {
    return static_cast<std::size_t>(index - 1);
  }
  return ToColor(colors_[index].color);
}

void ColorTool::Hover(const std::optional<PickHit>& hit) {
  if (!is_active_ || (!hit && !hovered_hit_)) {
    return;
  }
  hovered_hit_ = hit && !hit->is_on_cut ? hit : std::nullopt;
  if (hovered_hit_ && CanBrush()) {
    features_.FeaturesOf(*document_->scene(),
                         *hovered_hit_);  // So that the first stroke can start.
  }
  UpdateArea();
  emit changed();
}

void ColorTool::UpdateArea() {
  if (!is_active_ || is_sampling_ || !hovered_hit_ || target_ != Target::Face) {
    hovered_area_.reset();
    return;
  }
  const PickHit& hit = *hovered_hit_;
  // It is the same for all of its triangles, and finding a large one takes a while.
  if (hovered_area_ && area_hit_ && area_hit_->instance == hit.instance &&
      area_hit_->part == hit.part &&
      std::ranges::binary_search(hovered_area_->triangles, hit.triangle)) {
    return;
  }
  hovered_area_ = features_.AreaAt(*document_->scene(), hit, angle_);
  area_hit_ = hit;
}

std::optional<Bounds> ColorTool::HoveredBounds() const {
  if (!is_active_ || is_sampling_ || !hovered_hit_ || target_ == Target::Face ||
      target_ == Target::Brush) {
    return std::nullopt;
  }
  const Scene& scene = *document_->scene();
  const Selection copy = {hovered_hit_->instance};
  if (target_ == Target::Part) {
    const auto alone = WithOnlyPart(scene, hovered_hit_->instance, hovered_hit_->part);
    return alone ? alone->WorldBounds(copy) : std::nullopt;
  }
  return scene.WorldBounds(copy);
}

void ColorTool::Click(const PickHit& hit) {
  if (!is_active_ || hit.is_on_cut || CanBrush()) {
    return;
  }
  problem_.clear();
  if (is_sampling_) {
    Sample(hit);
  } else if (target_ == Target::Face) {
    waiting_click_ = hit;
    UseWaitingClick();
  } else {
    ColorWhole({hit.instance}, target_ == Target::Part ? std::optional(hit.part) : std::nullopt);
  }
  emit changed();
}

void ColorTool::UseWaitingClick() {
  if (!waiting_click_) {
    return;
  }
  const PickHit click = *waiting_click_;
  if (const auto area = features_.AreaAt(*document_->scene(), click, angle_)) {
    waiting_click_.reset();
    ColorFace(click, *area);
  } else if (!FeatureCache::MeshOf(*document_->scene(), click)) {
    waiting_click_.reset();
  }
}

bool ColorTool::CanEdit(ObjectId object) {
  const auto& objects = document_->scene()->objects;
  const auto found = std::ranges::find(objects, object, &Object::id);
  if (found == objects.end() || CanEditParts(*found)) {
    return true;
  }
  problem_ = tr("A copy of that object is locked.");
  return false;
}

void ColorTool::StartStroke(const PickHit& hit, bool removes) {
  if (!CanBrush()) {
    return;
  }
  FinishStroke();
  problem_.clear();
  Stroke stroke;
  stroke.scene = *document_->scene();
  const ColorChoice choice = removes ? NoColor{} : Choice();
  if (const auto* const filament = std::get_if<std::size_t>(&choice)) {
    stroke.state = *filament + 1;
  } else if (const auto* const color = std::get_if<Color>(&choice)) {
    const std::optional<std::size_t> number = AddToPalette(stroke.scene, *color);
    if (!number) {
      problem_ = tr("This document already has %1 painted colors. Use one of those.")
                     .arg(kMostPaletteColors);
      emit changed();
      return;
    }
    stroke.state = *number + 1;
  }
  if (stroke_) {
    // The last one still waits for the features of a large mesh. Both become one step.
    if (stroke_->state != stroke.state) {
      return;
    }
    finishes_stroke_ = false;
    StrokeTo(std::nullopt);
  } else {
    stroke_ = std::move(stroke);
  }
  StrokeTo(hit);
}

void ColorTool::StrokeTo(const std::optional<PickHit>& hit) {
  if (!stroke_ || finishes_stroke_) {
    return;
  }
  stroke_->waiting.push_back(hit && !hit->is_on_cut ? hit : std::nullopt);
  UseWaitingSpots(*stroke_);
  emit changed();
}

bool ColorTool::UseWaitingSpots(Stroke& stroke) {
  std::vector<std::optional<PickHit>>& waiting = stroke.waiting;
  std::size_t used = 0;
  for (; used < waiting.size(); ++used) {
    const std::optional<PickHit>& spot = waiting[used];
    if (spot && !features_.FeaturesOf(stroke.scene, *spot)) {
      break;
    }
    if (spot) {
      AddToStroke(stroke, *spot);
    }
    stroke.last = spot;
  }
  waiting.erase(waiting.begin(), waiting.begin() + static_cast<std::ptrdiff_t>(used));
  return waiting.empty();
}

void ColorTool::AddToStroke(Stroke& stroke, const PickHit& hit) {
  const auto same = std::ranges::find_if(stroke.parts, [&hit](const PartStroke& item) {
    return item.copy.object == hit.instance.object && item.part == hit.part;
  });
  auto part = same;
  if (part == stroke.parts.end()) {
    if (!CanEdit(hit.instance.object)) {
      return;
    }
    const Scene& scene = stroke.scene;
    const auto object = std::ranges::find(scene.objects, hit.instance.object, &Object::id);
    const Part& painted = object->parts[hit.part];
    part = stroke.parts.insert(
        part, {hit.instance, hit.part,
               PaintStroke(
                   painted, features_.FeaturesOf(scene, hit),
                   scene.WorldTransform(object->instances[hit.instance.index]) * painted.transform,
                   brush_size_ / 2, stroke.state)});
  } else if (part->copy != hit.instance) {
    return;  // Another copy of the same thing. It has the same painting anyway.
  }
  // Not through the air, if it was somewhere else in between.
  const bool is_apart =
      !stroke.last || stroke.last->instance != hit.instance || stroke.last->part != hit.part;
  part->stroke.MoveTo({static_cast<std::uint32_t>(hit.triangle), hit.point}, is_apart);
  stroke.preview = nullptr;
}

const ScenePtr& ColorTool::stroke_scene() {
  static const ScenePtr none;
  if (!stroke_ || stroke_->parts.empty()) {
    return none;
  }
  if (!stroke_->preview) {
    Scene scene = stroke_->scene;
    for (const PartStroke& item : stroke_->parts) {
      const auto object = std::ranges::find(scene.objects, item.copy.object, &Object::id);
      object->parts[item.part].surface = item.stroke.Result();
    }
    stroke_->preview = std::make_shared<const Scene>(std::move(scene));
  }
  return stroke_->preview;
}

void ColorTool::FinishStroke() {
  if (!stroke_) {
    return;
  }
  if (!stroke_->waiting.empty() && !UseWaitingSpots(*stroke_)) {
    finishes_stroke_ = true;
    return;
  }
  const ScenePtr scene = stroke_scene();
  const QString name = stroke_->state == 0 ? tr("Remove Painting") : tr("Paint");
  stroke_.reset();
  finishes_stroke_ = false;
  // If nothing was painted, a color that is new in the palette is no change.
  const auto surface_of = [](const Part& part) {
    return part.surface ? *part.surface : SurfaceColors();
  };
  const bool is_changed =
      scene &&
      !std::ranges::equal(scene->objects, document_->scene()->objects,
                          [&surface_of](const Object& a, const Object& b) {
                            return std::ranges::equal(a.parts, b.parts, {}, surface_of, surface_of);
                          });
  if (is_changed) {
    document_->CommitPreview(name, *scene);
  }
  emit changed();
}

bool ColorTool::CancelStroke() {
  if (!stroke_) {
    return false;
  }
  stroke_.reset();
  finishes_stroke_ = false;
  emit changed();
  return true;
}

void ColorTool::ColorFace(const PickHit& hit, const SurfaceArea& area) {
  if (CanEdit(hit.instance.object)) {
    document_->CommitPreview(
        tr("Color Face"), WithTrianglesColored(*document_->scene(), hit.instance.object, hit.part,
                                               area.triangles, Choice()));
  }
}

void ColorTool::ColorWhole(const std::vector<InstanceId>& copies, std::optional<std::size_t> part) {
  std::set<ObjectId> ids;
  for (const InstanceId& copy : copies) {
    if (!CanEdit(copy.object)) {
      return;
    }
    ids.insert(copy.object);
  }
  const Scene& scene = *document_->scene();
  if (keeps_painting_ && current_ != 0) {
    // Otherwise the user wonders why nothing happens.
    const bool is_seen = std::ranges::any_of(scene.objects, [&](const Object& object) {
      return ids.contains(object.id) &&
             (part ? *part < object.parts.size() && !IsAllPainted(object.parts[*part])
                   : !std::ranges::all_of(object.parts, IsAllPainted));
    });
    if (!is_seen) {
      problem_ = tr("All of it is painted. Turn off “Keep painting” to replace that.");
      return;
    }
  }
  if (part) {
    document_->CommitPreview(
        tr("Color Part"), WithPartColored(scene, *ids.begin(), *part, Choice(), keeps_painting_));
  } else {
    document_->CommitPreview(ids.size() == 1 ? tr("Color Object") : tr("Color Objects"),
                             WithObjectsColored(scene, ids, Choice(), keeps_painting_));
  }
}

void ColorTool::colorSelection() {
  if (!is_active_ || document_->selection().empty()) {
    return;
  }
  problem_.clear();
  ColorWhole({document_->selection().begin(), document_->selection().end()},
             document_->selected_part());
  emit changed();
}

}  // namespace mulciber
