#include "color_tool.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <utility>

#include "core/document/part_edit.h"

namespace mulciber {

ColorTool::ColorTool(QObject* parent) : QObject(parent) {
  UpdateColors();
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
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
  features_.Clear();
  Forget();
  emit changed();
}

void ColorTool::Forget() {
  hovered_hit_.reset();
  waiting_click_.reset();
  hovered_area_.reset();
  area_hit_.reset();
  problem_.clear();
}

void ColorTool::UpdateColors() {
  QList<ColorItem> colors;
  const std::vector<Color> filaments =
      document_ ? document_->scene()->filaments : std::vector<Color>();
  has_filaments_ = !filaments.empty();
  if (has_filaments_) {
    colors.push_back({tr("Remove painting"), Qt::transparent});
    for (const Color& color : filaments) {
      colors.push_back(
          {tr("Filament %1").arg(colors.size()), QColor(color.red, color.green, color.blue)});
    }
  } else {
    colors = {{tr("Remove color"), Qt::transparent}, {tr("Red"), QColor(0xd32f2f)},
              {tr("Orange"), QColor(0xf57c00)},      {tr("Yellow"), QColor(0xfdd835)},
              {tr("Green"), QColor(0x388e3c)},       {tr("Blue"), QColor(0x1976d2)},
              {tr("Purple"), QColor(0x7b1fa2)},      {tr("Brown"), QColor(0x795548)},
              {tr("Black"), QColor(0x202020)},       {tr("Gray"), QColor(0x9e9e9e)},
              {tr("White"), QColor(0xffffff)}};
    if (own_color_) {
      colors.push_back({tr("Your color"), *own_color_});
    }
  }
  const auto is_same = [](const ColorItem& a, const ColorItem& b) {
    return a.name == b.name && a.color == b.color;
  };
  if (!std::ranges::equal(colors, colors_, is_same)) {
    colors_ = std::move(colors);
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
  own_color_ = QColor(color.red(), color.green(), color.blue());
  UpdateColors();
  setCurrent(static_cast<int>(colors_.size()) - 1);
}

void ColorTool::setTarget(int target) {
  const auto chosen = static_cast<Target>(target);
  if (chosen != target_ && target >= 0 && target <= static_cast<int>(Target::Face)) {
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

void ColorTool::setKeepsPainting(bool keeps) {
  if (keeps != keeps_painting_) {
    keeps_painting_ = keeps;
    problem_.clear();
    emit changed();
  }
}

ColorChoice ColorTool::Choice() const {
  if (current_ == 0) {
    return NoColor{};
  }
  if (has_filaments_) {
    return static_cast<std::size_t>(current_ - 1);
  }
  const QColor& color = colors_[current_].color;
  return Color{static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
               static_cast<std::uint8_t>(color.blue()), 255};
}

void ColorTool::Hover(const std::optional<PickHit>& hit) {
  if (!is_active_ || (!hit && !hovered_hit_)) {
    return;
  }
  hovered_hit_ = hit && !hit->is_on_cut ? hit : std::nullopt;
  UpdateArea();
  emit changed();
}

void ColorTool::UpdateArea() {
  if (!is_active_ || !hovered_hit_ || target_ != Target::Face) {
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
  if (!is_active_ || !hovered_hit_ || target_ == Target::Face) {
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
  if (!is_active_ || hit.is_on_cut) {
    return;
  }
  problem_.clear();
  if (target_ == Target::Face) {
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
