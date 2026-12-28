#include "face_tool.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "background.h"
#include "core/document/part_edit.h"
#include "core/document/place.h"
#include "core/document/screw_place.h"

namespace mulciber {

FaceTool::FaceTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
    if (hovered_hit_ && !hovered_) {
      Hover(hovered_hit_);
    }
  });
}

FaceTool::~FaceTool() { StopWork(); }

void FaceTool::setDocument(DocumentModel* document) {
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
    connect(document_, &DocumentModel::isolationChanged, this, [this] {
      if (is_active_) {
        Forget();
      }
    });
  }
  emit documentChanged();
}

void FaceTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  Forget();
}

void FaceTool::Forget() {
  StopWork();
  hovered_hit_.reset();
  hovered_.reset();
  waiting_click_.reset();
  face_.reset();
  distance_ = 0;
  preview_.reset();
  problem_.clear();
  emit changed();
}

void FaceTool::back() {
  if (face_ || waiting_click_) {
    Forget();
  } else {
    setActive(false);
  }
}

std::optional<Feature> FaceTool::FeatureAt(const PickHit& hit) {
  return hit.is_on_cut ? std::nullopt : features_.At(*document_->scene(), {hit, 0});
}

void FaceTool::Hover(const std::optional<PickHit>& hit) {
  if (!is_active_ || (!hit && !hovered_hit_)) {
    return;
  }
  hovered_hit_ = hit;
  hovered_ = hit ? FeatureAt(*hit) : std::nullopt;
  if (hovered_ && hovered_->kind != Feature::Kind::kFace) {
    hovered_.reset();
  }
  emit changed();
}

void FaceTool::Click(const PickHit& hit) {
  if (!is_active_ || hit.is_on_cut) {
    return;
  }
  hovered_.reset();
  hovered_hit_.reset();
  waiting_click_ = hit;
  UseWaitingClick();
  emit changed();
}

void FaceTool::UseWaitingClick() {
  if (!waiting_click_) {
    return;
  }
  const PickHit click = *waiting_click_;
  if (const auto feature = FeatureAt(click)) {
    waiting_click_.reset();
    Use(click, *feature);
  } else if (!FeatureCache::MeshOf(*document_->scene(), click)) {
    waiting_click_.reset();
  }
}

void FaceTool::Use(const PickHit& hit, const Feature& feature) {
  const auto& objects = document_->scene()->objects;
  const auto object = std::ranges::find(objects, hit.instance.object, &Object::id);
  if (object == objects.end() || hit.part >= object->parts.size()) {
    return;
  }
  Forget();
  if (!CanEditParts(*object)) {
    problem_ = tr("That object is locked.");
  } else if (feature.kind != Feature::Kind::kFace) {
    problem_ = tr("That isn't a flat face.");
  } else {
    face_ = feature;
    request_ = {.copy = hit.instance, .part = hit.part, .triangle = hit.triangle};
  }
  emit changed();
}

Matrix4 FaceTool::HandleFrame() const {
  if (!face_) {
    return {};
  }
  return ScrewToWorld({MiddleOfFace(*face_) + face_->direction * distance_, face_->direction});
}

void FaceTool::setDistance(double millimeters) {
  constexpr double kMost = 10'000;
  if (!face_ || !std::isfinite(millimeters)) {
    return;
  }
  const double distance = std::clamp(millimeters, -kMost, kMost);
  if (distance != distance_) {
    distance_ = distance;
    Update();
  }
}

void FaceTool::Update() {
  constexpr double kNothing = 1e-6;
  if (std::abs(distance_) < kNothing) {
    StopWork();
    preview_.reset();
    problem_.clear();
  } else if (running_) {
    // Ends first, so that something is seen while dragging.
    is_outdated_ = true;
  } else {
    StartWork();
  }
  emit changed();
}

void FaceTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
  is_outdated_ = false;
}

void FaceTool::StartWork() {
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  request_.distance_mm = distance_;
  RunInBackground<Result>(
      this,
      [work, scene = document_->scene(), request = request_] {
        return std::make_shared<const std::variant<Scene, MoveFaceError>>(
            WithFaceMoved(*scene, request, *work));
      },
      [this, work](const Result& result) { Receive(work, result); });
}

void FaceTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work != running_) {
    return;
  }
  const bool is_outdated = is_outdated_;
  StopWork();
  preview_.reset();
  problem_.clear();
  if (const auto* error = std::get_if<MoveFaceError>(result.get())) {
    switch (*error) {
      case MoveFaceError::kNotSolid:
        problem_ = tr("This object isn't a closed solid. Repair it first.");
        break;
      case MoveFaceError::kTooFar:
        problem_ = tr("The sides meet before that. Choose a shorter way.");
        break;
      case MoveFaceError::kNothingLeft:
        problem_ = tr("Nothing would be left.");
        break;
      default:
        problem_ = tr("This face can't be moved that far.");
        break;
    }
  } else {
    preview_ = ScenePtr(result, &std::get<Scene>(*result));
  }
  if (is_outdated) {
    StartWork();
  }
  emit changed();
}

void FaceTool::apply() {
  if (canApply()) {
    const ScenePtr result = preview_;
    document_->CommitPreview(tr("Move Face"), *result);
  }
}

}  // namespace mulciber
