#include "face_select_tool.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/document/mesh_edit.h"
#include "core/document/part_edit.h"
#include "user_settings.h"

namespace mulciber {

FaceSelectTool::FaceSelectTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClicks();
    UpdateHovered();
    emit changed();
  });
  connect(&UserSettings::Instance(), &UserSettings::changed, this,
          &FaceSelectTool::selectionChanged);  // Units of the area.
}

void FaceSelectTool::setDocument(DocumentModel* document) {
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
        waiting_clicks_.clear();
        ForgetHovered();
        problem_.clear();
        selection_.KeepOnly(*document_->scene());
        UpdateSurface();  // It may have been moved.
        emit changed();
      }
    });
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void FaceSelectTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  waiting_clicks_.clear();
  ForgetHovered();
  problem_.clear();
  selection_.Clear();
  UpdateSurface();
  emit changed();
}

void FaceSelectTool::ForgetHovered() {
  hovered_hit_.reset();
  hovered_area_.reset();
  area_hit_.reset();
}

void FaceSelectTool::setKind(int kind) {
  const auto chosen = static_cast<Kind>(kind);
  if (chosen != kind_ && kind >= 0 && kind <= static_cast<int>(Kind::Smooth)) {
    kind_ = chosen;
    ForgetHovered();
    emit changed();
  }
}

void FaceSelectTool::setAngle(double degrees) {
  if (!std::isfinite(degrees)) {
    return;
  }
  const double angle = std::clamp(degrees, 0.0, 180.0);
  if (angle != angle_) {
    angle_ = angle;
    ForgetHovered();
    emit changed();
  }
}

QString FaceSelectTool::area() const {
  return document_ ? UserSettings::Instance().AreaText(selection_.Area(*document_->scene()))
                   : QString();
}

void FaceSelectTool::clear() {
  waiting_clicks_.clear();
  problem_.clear();
  selection_.Clear();
  UpdateSurface();
  emit changed();
}

void FaceSelectTool::back() {
  if (selection_.empty() && waiting_clicks_.empty()) {
    setActive(false);
  } else {
    clear();
  }
}

std::optional<SurfaceArea> FaceSelectTool::AreaAt(const PickHit& hit) {
  const Scene& scene = *document_->scene();
  if (kind_ != Kind::OneTriangle) {
    return features_.AreaAt(scene, hit, kind_ == Kind::Flat ? 0 : angle_);
  }
  const auto object = std::ranges::find(scene.objects, hit.instance.object, &Object::id);
  const MeshPtr mesh = FeatureCache::MeshOf(scene, hit);
  if (!mesh || hit.instance.index >= object->instances.size() ||
      hit.triangle >= mesh->triangles().size()) {
    return std::nullopt;
  }
  const Matrix4 world = scene.WorldTransform(object->instances[hit.instance.index]) *
                        object->parts[hit.part].transform;
  const Triangle& corners = mesh->triangles()[hit.triangle];
  SurfaceArea result{{static_cast<std::uint32_t>(hit.triangle)}, {}};
  for (std::size_t i = 0; i < corners.size(); ++i) {
    result.outline.push_back(
        {world.TransformPoint(ToDouble(mesh->vertices()[corners.at(i)])),
         world.TransformPoint(ToDouble(mesh->vertices()[corners.at((i + 1) % corners.size())]))});
  }
  return result;
}

void FaceSelectTool::Hover(const std::optional<PickHit>& hit) {
  if (!is_active_ || (!hit && !hovered_hit_)) {
    return;
  }
  hovered_hit_ = hit && !hit->is_on_cut ? hit : std::nullopt;
  UpdateHovered();
  emit changed();
}

void FaceSelectTool::UpdateHovered() {
  if (!is_active_ || !hovered_hit_) {
    hovered_area_.reset();
    return;
  }
  // It is the same for all of its triangles, and finding a large one takes a while.
  const PickHit& hit = *hovered_hit_;
  if (hovered_area_ && area_hit_ && area_hit_->instance == hit.instance &&
      area_hit_->part == hit.part &&
      std::ranges::binary_search(hovered_area_->triangles, hit.triangle)) {
    return;
  }
  hovered_area_ = AreaAt(hit);
  area_hit_ = hit;
}

void FaceSelectTool::Click(const std::optional<PickHit>& hit, bool adds) {
  if (!is_active_ || (hit && hit->is_on_cut)) {
    return;
  }
  problem_.clear();
  if (!adds) {
    waiting_clicks_.clear();
  }
  if (hit) {
    waiting_clicks_.push_back({*hit, adds});
    UseWaitingClicks();
  } else if (!adds) {
    selection_.Clear();
    UpdateSurface();
  }
  emit changed();
}

void FaceSelectTool::UseWaitingClicks() {
  bool is_changed = false;
  while (!waiting_clicks_.empty()) {
    const WaitingClick click = waiting_clicks_.front();
    const auto area = AreaAt(click.hit);
    if (!area && FeatureCache::MeshOf(*document_->scene(), click.hit)) {
      break;  // Not ready yet. Those after it wait too, so that they stay in order.
    }
    waiting_clicks_.erase(waiting_clicks_.begin());
    if (area) {
      if (!click.adds) {
        selection_.Clear();
      }
      selection_.Toggle(*document_->scene(), {click.hit.instance.object, click.hit.part},
                        area->triangles);
      is_changed = true;
    }
  }
  if (is_changed) {
    UpdateSurface();
  }
}

void FaceSelectTool::UpdateSurface() {
  if (selection_.empty()) {
    surface_.reset();
    border_.reset();
  } else {
    const ScenePtr scene = document_->scene();
    const Selection hidden = document_->Hidden(*scene);
    surface_ = std::make_shared<const std::vector<Facet>>(selection_.Facets(*scene, hidden));
    auto border = selection_.Border(*scene, hidden);
    border_ = std::make_shared<const std::vector<std::array<Vec3d, 2>>>(
        border.empty() ? BoxAround(*surface_) : std::move(border));
  }
  emit selectionChanged();
}

void FaceSelectTool::color(const ColorTool* colors, int index) {
  if (!is_active_ || selection_.empty() || colors == nullptr || index < 0 ||
      index >= colors->colors().size()) {
    return;
  }
  problem_.clear();
  const Scene& scene = *document_->scene();
  for (const ObjectId id : selection_.Objects()) {
    const auto object = std::ranges::find(scene.objects, id, &Object::id);
    if (object != scene.objects.end() && !CanEditParts(*object)) {
      problem_ = tr("A copy of “%1” is locked.").arg(QString::fromStdString(object->name));
      emit changed();
      return;
    }
  }
  document_->CommitPreview(tr("Color Faces"), selection_.Colored(scene, colors->ChoiceAt(index)));
}

}  // namespace mulciber
