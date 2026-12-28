#include "text_tool.h"

#include <algorithm>

#include "core/document/part_edit.h"
#include "core/document/work_plane.h"

namespace mulciber {

TextTool::TextTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
    if (hovered_hit_ && !hovered_) {
      Hover(hovered_hit_);
    }
  });
}

void TextTool::setDocument(DocumentModel* document) {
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
  }
  emit documentChanged();
}

void TextTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  Forget();
}

void TextTool::Forget() {
  hovered_hit_.reset();
  hovered_.reset();
  waiting_click_.reset();
  problem_.clear();
  emit changed();
}

void TextTool::setCuts(bool value) {
  if (value != cuts_) {
    cuts_ = value;
    emit changed();
  }
}

void TextTool::Hover(const std::optional<PickHit>& hit) {
  if (!is_active_ || (!hit && !hovered_hit_)) {
    return;
  }
  hovered_hit_ = hit;
  hovered_.reset();
  if (hit && !hit->is_on_cut) {
    hovered_ = features_.At(*document_->scene(), {*hit, 0});
    if (hovered_ && hovered_->kind != Feature::Kind::kFace) {
      hovered_.reset();
    }
  }
  emit changed();
}

void TextTool::Click(const PickHit& hit) {
  if (is_active_ && !hit.is_on_cut) {
    waiting_click_ = hit;
    UseWaitingClick();
  }
}

void TextTool::UseWaitingClick() {
  if (!waiting_click_) {
    return;
  }
  const PickHit click = *waiting_click_;
  const ScenePtr scene = document_->scene();
  const auto feature = features_.At(*scene, {click, 0});
  if (!feature) {
    if (!FeatureCache::MeshOf(*scene, click)) {
      waiting_click_.reset();
    }
    return;
  }
  waiting_click_.reset();
  const auto object = std::ranges::find(scene->objects, click.instance.object, &Object::id);
  if (object == scene->objects.end() || click.part >= object->parts.size()) {
    return;
  }
  if (object->parts[click.part].role != PartRole::kNormal) {
    problem_ = tr("That isn't printed. Click a face of the object itself.");
  } else if (!CanEditParts(*object)) {
    problem_ = tr("That object is locked.");
  } else if (feature->kind != Feature::Kind::kFace) {
    problem_ = tr("That isn't flat. Click a flat face.");
  } else {
    setActive(false);
    document_->AddTextToFace(click.instance, FrameOnFace(click.point, feature->direction), cuts_);
    return;
  }
  emit changed();
}

}  // namespace mulciber
