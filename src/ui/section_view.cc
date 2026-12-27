#include "section_view.h"

#include <algorithm>
#include <cmath>

#include "core/document/arrange.h"

namespace mulciber {

void SectionView::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &SectionView::DocumentChanged);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
    connect(document_, &DocumentModel::originChanged, this, [this] {
      corner_ = document_->ZeroNear(plane_.point);
      emit changed();
    });
  }
  emit documentChanged();
}

void SectionView::DocumentChanged() {
  if (!is_active_) {
    return;
  }
  if (const auto bounds = document_->scene()->WorldBounds()) {
    bounds_ = *bounds;
    emit changed();
  } else {
    setActive(false);
  }
}

void SectionView::setActive(bool active) {
  if (active == is_active_) {
    return;
  }
  if (active) {
    const std::optional<Bounds> all =
        document_ ? document_->scene()->WorldBounds() : std::optional<Bounds>();
    if (!all) {
      return;
    }
    const Scene& scene = *document_->scene();
    bounds_ = *all;
    plane_ = {.point = scene.WorldBounds(document_->selection()).value_or(*all).center()};
    plane_.SetArrow({0, -1, 0});
    corner_ = document_->ZeroNear(plane_.point);
  }
  is_active_ = active;
  emit changed();
}

std::optional<Cut> SectionView::cut() const {
  return is_active_ ? std::optional(Cut{plane_.point, plane_.Arrow()}) : std::nullopt;
}

Vec3d SectionView::Forward() const {
  const Vec3d arrow = plane_.Arrow();
  double largest = arrow.x;
  for (const double part : {arrow.y, arrow.z}) {
    // Leaning by 45 degrees, rounding shouldn't decide.
    if (std::abs(part) > std::abs(largest) + 1e-9) {
      largest = part;
    }
  }
  return arrow * (largest < 0 ? -1 : 1);
}

double SectionView::position() const { return Dot(Forward(), plane_.point - corner_); }

std::array<double, 2> SectionView::Range() const {
  const Vec3d forward = Forward();
  const Vec3d half = bounds_.size() * 0.5;
  const double middle = Dot(forward, bounds_.center() - corner_);
  const double reach =
      std::abs(forward.x) * half.x + std::abs(forward.y) * half.y + std::abs(forward.z) * half.z;
  return {middle - reach, middle + reach};
}

void SectionView::setPosition(double millimeters) {
  const double change = millimeters - position();
  if (std::isfinite(change) && change != 0) {
    plane_.point = plane_.point + Forward() * change;
    emit changed();
  }
}

void SectionView::setLeanBack(double degrees) {
  if (std::isfinite(degrees) && degrees != plane_.lean_back) {
    plane_.lean_back = std::clamp(degrees, -90.0, 90.0);
    emit changed();
  }
}

void SectionView::setLeanRight(double degrees) {
  if (std::isfinite(degrees) && degrees != plane_.lean_right) {
    plane_.lean_right = std::remainder(degrees, 360.0);
    emit changed();
  }
}

void SectionView::Turn(const Vec3d& arrow) {
  // Where the plane was may be far beside what there is to see.
  plane_.point = {std::clamp(plane_.point.x, bounds_.minimum.x, bounds_.maximum.x),
                  std::clamp(plane_.point.y, bounds_.minimum.y, bounds_.maximum.y),
                  std::clamp(plane_.point.z, bounds_.minimum.z, bounds_.maximum.z)};
  plane_.SetArrow(arrow);
  emit changed();
}

void SectionView::turnAround() {
  plane_.SetArrow(plane_.Arrow() * -1);
  emit changed();
}

void SectionView::SetPlaneFrame(const Matrix4& frame) {
  plane_.SetFrame(frame);
  emit changed();
}

}  // namespace mulciber
