#include "place_tool.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "core/document/arrange.h"

namespace mulciber {

PlaceTool::PlaceTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClicks();
    if (hovered_hit_ && !hovered_) {
      Hover(hovered_hit_);
    }
  });
}

void PlaceTool::setDocument(DocumentModel* document) {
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
      if (is_active_) {
        features_.KeepOnly(*document_->scene());
        Forget();
      }
    });
    const auto forget = [this] {
      if (is_active_ && !is_selecting_) {
        Forget();
      }
    };
    connect(document_, &DocumentModel::selectionChanged, this, forget);
    connect(document_, &DocumentModel::isolationChanged, this, forget);
  }
  emit documentChanged();
}

void PlaceTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  Forget();
}

void PlaceTool::Forget() {
  hovered_hit_.reset();
  hovered_.reset();
  waiting_clicks_.clear();
  moving_.reset();
  target_.reset();
  preview_.reset();
  problem_.clear();
  // These belong to the two that were clicked. How to line up stays.
  options_ = {.line_up = options_.line_up, .lines_up_heights = options_.lines_up_heights};
  emit changed();
}

void PlaceTool::back() {
  if (target_) {
    target_.reset();
    problem_.clear();
    UpdatePreview();
  } else if (moving_ || !waiting_clicks_.empty()) {
    Forget();
  } else {
    setActive(false);
  }
}

QString PlaceTool::movingName() const {
  if (!document_ || !moving_) {
    return {};
  }
  const Selection& selection = document_->selection();
  if (selection.size() != 1) {
    return tr("%n object(s)", nullptr, static_cast<int>(selection.size()));
  }
  const auto& objects = document_->scene()->objects;
  const auto object = std::ranges::find(objects, selection.begin()->object, &Object::id);
  return object != objects.end() ? QString::fromStdString(object->name) : QString();
}

void PlaceTool::setLineUp(int line_up) {
  const auto chosen = static_cast<PlaceOptions::LineUp>(std::clamp(line_up, 0, 2));
  if (chosen != options_.line_up) {
    options_.line_up = chosen;
    UpdatePreview();
  }
}

void PlaceTool::SetNumber(double& number, double value) {
  if (std::isfinite(value) && value != number) {
    number = value;
    UpdatePreview();
  }
}

void PlaceTool::setTurn(double degrees) {
  if (std::isfinite(degrees)) {
    SetNumber(options_.turn_degrees, std::remainder(degrees, 360.0));
  }
}

void PlaceTool::setTurnedOver(bool value) {
  if (value != options_.is_turned_over) {
    options_.is_turned_over = value;
    UpdatePreview();
  }
}

void PlaceTool::setLinesUpHeights(bool value) {
  if (value != options_.lines_up_heights) {
    options_.lines_up_heights = value;
    UpdatePreview();
  }
}

void PlaceTool::Hover(const std::optional<PickHit>& hit) {
  if (!is_active_ || target_ || (!hit && !hovered_hit_)) {
    return;
  }
  hovered_hit_ = hit;
  hovered_.reset();
  if (hit && !hit->is_on_cut) {
    hovered_ = features_.At(*document_->scene(), {*hit, 0});
    if (hovered_ && hovered_->kind != Feature::Kind::kFace && !IsRoundThing(*hovered_)) {
      hovered_.reset();
    }
  }
  emit changed();
}

void PlaceTool::Click(const PickHit& hit) {
  if (!is_active_ || target_ || hit.is_on_cut) {
    return;
  }
  hovered_.reset();
  hovered_hit_.reset();
  waiting_clicks_.push_back(hit);
  UseWaitingClicks();
  emit changed();
}

void PlaceTool::UseWaitingClicks() {
  while (!waiting_clicks_.empty()) {
    const PickHit hit = waiting_clicks_.front();
    const Scene& scene = *document_->scene();
    const auto feature = features_.At(scene, {hit, 0});
    if (!feature && FeatureCache::MeshOf(scene, hit)) {
      return;
    }
    waiting_clicks_.erase(waiting_clicks_.begin());
    if (feature && !target_) {
      Use(hit, *feature);
    }
  }
}

void PlaceTool::Use(const PickHit& hit, const Feature& feature) {
  problem_.clear();
  if (feature.kind != Feature::Kind::kFace && !IsRoundThing(feature)) {
    problem_ = tr("That is neither flat nor round. Click a flat face, a hole or a pin.");
  } else if (!moving_) {
    // Whole objects move, so a part doesn't stay selected.
    if (!document_->selection().contains(hit.instance) || document_->selected_part()) {
      is_selecting_ = true;
      document_->SetSelection({hit.instance});
      is_selecting_ = false;
    }
    if (!document_->selection().contains(hit.instance)) {
      problem_ = tr("That object is locked, so it can't move.");
    } else {
      moving_ = feature;
    }
  } else if (document_->selection().contains(hit.instance)) {
    problem_ = tr("That moves too. Click another object.");
  } else if (!CanPlaceWith(*moving_, feature)) {
    problem_ = IsRoundThing(*moving_) ? tr("Click a round hole or a pin, as the first one.")
                                      : tr("Click a flat face, as the first one.");
  } else {
    target_ = feature;
  }
  UpdatePreview();
}

std::optional<Matrix4> PlaceTool::Change() const {
  return moving_ && target_ ? PlacementOf(*moving_, *target_, options_) : std::nullopt;
}

void PlaceTool::UpdatePreview() {
  preview_.reset();
  if (const auto change = Change()) {
    if (auto scene = Transformed(*document_->scene(), document_->selection(), *change)) {
      preview_ = std::make_shared<const Scene>(*std::move(scene));
    } else {
      problem_ = tr("That would be too far away.");
    }
  }
  emit changed();
}

void PlaceTool::apply() {
  const auto change = Change();
  if (canApply() && change) {
    const QString name = isRound() ? tr("Put in Line") : tr("Place Against");
    // It may already be there, except for rounding.
    constexpr double kNothing = 1e-9;
    const auto stays = [&](const Vec3d& point) {
      return Length(change->TransformPoint(point) - point) < kNothing;
    };
    if (stays({}) && stays({1, 0, 0}) && stays({0, 1, 0})) {
      Forget();
    } else {
      document_->TransformSelection(*change, name);
    }
  }
}

}  // namespace mulciber
