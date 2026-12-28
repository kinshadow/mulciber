#include "work_plane_tool.h"

#include <cmath>

#include "core/document/place.h"

namespace mulciber {

WorkPlaneTool::WorkPlaneTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
    if (hovered_hit_ && !hovered_) {
      Hover(hovered_hit_);
    }
  });
}

void WorkPlaneTool::setDocument(DocumentModel* document) {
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
        hovered_hit_.reset();
        hovered_.reset();
        waiting_click_.reset();
        emit changed();
      }
    });
    connect(document_, &DocumentModel::originChanged, this, [this] {
      if (!hasPlane()) {
        plane_ = {};
      }
      emit changed();
    });
  }
  emit documentChanged();
}

void WorkPlaneTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  hovered_hit_.reset();
  hovered_.reset();
  waiting_click_.reset();
  problem_.clear();
  emit changed();
}

void WorkPlaneTool::startOnGround() {
  if (!document_) {
    return;
  }
  const Bed& bed = document_->scene()->bed;
  Use(Matrix4::Translation(DocumentModel::IsDesign()
                               ? document_->origin()
                               : Vec3d{bed.width_mm / 2, bed.depth_mm / 2, 0}));
}

void WorkPlaneTool::leavePlane() {
  if (document_) {
    document_->SetWorkPlane(std::nullopt);
  }
  setActive(false);
}

void WorkPlaneTool::Use(const Matrix4& start) {
  problem_.clear();
  plane_ = {.start = start};
  document_->SetWorkPlane(plane_.Frame());
  emit changed();
}

void WorkPlaneTool::SetNumber(double& number, double value) {
  constexpr double kFarthest = 1e5;
  if (hasPlane() && std::abs(value) <= kFarthest && value != number) {
    number = value;
    document_->SetWorkPlane(plane_.Frame());
    emit changed();
  }
}

void WorkPlaneTool::SetAngle(double& number, double degrees) {
  if (std::isfinite(degrees)) {
    SetNumber(number, std::remainder(degrees, 360.0));
  }
}

void WorkPlaneTool::Hover(const std::optional<PickHit>& hit) {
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

void WorkPlaneTool::Click(const PickHit& hit) {
  if (is_active_ && !hit.is_on_cut) {
    waiting_click_ = hit;
    UseWaitingClick();
  }
}

void WorkPlaneTool::UseWaitingClick() {
  if (!waiting_click_) {
    return;
  }
  const PickHit click = *waiting_click_;
  const Scene& scene = *document_->scene();
  const auto feature = features_.At(scene, {click, 0});
  if (!feature) {
    if (!FeatureCache::MeshOf(scene, click)) {
      waiting_click_.reset();
    }
    return;
  }
  waiting_click_.reset();
  if (feature->kind == Feature::Kind::kFace) {
    Use(FrameOnFace(MiddleOfFace(*feature), feature->direction));
  } else {
    problem_ = tr("That isn't flat. Click a flat face.");
    emit changed();
  }
}

}  // namespace mulciber
