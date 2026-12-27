#include "screw_tool.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "core/document/part_edit.h"
#include "core/document/place.h"
#include "user_settings.h"

namespace mulciber {

ScrewTool::ScrewTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
    if (hovered_place_ && !hovered_) {
      hovered_ = FeatureAt(*hovered_place_);
      emit changed();
    }
  });
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &ScrewTool::SettingsChanged);
  UseUsualNumbers();
}

void ScrewTool::setDocument(DocumentModel* document) {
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

void ScrewTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  Forget();
}

void ScrewTool::Forget() {
  hovered_place_.reset();
  hovered_.reset();
  waiting_click_.reset();
  place_.reset();
  preview_.reset();
  problem_.clear();
  shift_x_ = 0;
  shift_y_ = 0;
  emit changed();
}

void ScrewTool::back() {
  if (place_ || waiting_click_) {
    Forget();
  } else {
    setActive(false);
  }
}

void ScrewTool::UseUsualNumbers() {
  const double allowance = UserSettings::Instance().settings().hole_allowance.value;
  hole_ = UsualHole(hole_.kind, ScrewSizes()[size_]);
  hole_.allowance = allowance;
  // Inserts have a depth. The others mostly go through.
  const bool is_insert = hole_.kind == ScrewHoleKind::kInsert;
  if (is_insert) {
    depth_ = hole_.depth;
  }
  if (is_insert != (end_ == End::kAtDepth)) {
    end_ = is_insert ? End::kAtDepth : End::kBehindWall;
  }
}

void ScrewTool::setKind(int kind) {
  const auto chosen = static_cast<ScrewHoleKind>(std::clamp(kind, 0, kScrewHoleKindCount - 1));
  if (chosen == hole_.kind) {
    return;
  }
  hole_.kind = chosen;
  if (!sizes().contains(size())) {
    constexpr std::size_t kM3 = 2;
    size_ = kM3;
  }
  UseUsualNumbers();
  UpdatePreview();
}

QStringList ScrewTool::sizes() const {
  QStringList result;
  for (const ScrewSize& size : ScrewSizes()) {
    if (hole_.kind != ScrewHoleKind::kInsert || size.insert_hole_width > 0) {
      result.append(QString::fromUtf8(size.name.data(), static_cast<qsizetype>(size.name.size())));
    }
  }
  return result;
}

QString ScrewTool::size() const {
  const std::string_view name = ScrewSizes()[size_].name;
  return QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()));
}

void ScrewTool::setSize(const QString& name) {
  const auto sizes = ScrewSizes();
  const std::string wanted = name.toStdString();
  const auto found = std::ranges::find(sizes, wanted, &ScrewSize::name);
  if (found != sizes.end() && this->sizes().contains(name)) {
    size_ = static_cast<std::size_t>(found - sizes.begin());
    const End end = end_;
    UseUsualNumbers();
    end_ = end;
    UpdatePreview();
  }
}

void ScrewTool::SetNumber(double& number, double value) {
  if (std::isfinite(value) && value != number) {
    number = value;
    hole_ = Corrected(hole_);
    UpdatePreview();
  }
}

void ScrewTool::setAllowance(double millimeters) {
  if (std::isfinite(millimeters)) {
    UserSettings::Instance().setHoleAllowance(millimeters);
  }
}

void ScrewTool::SettingsChanged() {
  const double allowance = UserSettings::Instance().settings().hole_allowance.value;
  if (allowance != hole_.allowance) {
    hole_.allowance = allowance;
    UpdatePreview();
  } else {
    emit changed();  // The unit may be another one.
  }
}

void ScrewTool::setEnd(int end) {
  const auto chosen = static_cast<End>(std::clamp(end, 0, 2));
  if (chosen != end_) {
    end_ = chosen;
    UpdatePreview();
  }
}

void ScrewTool::setDepth(double millimeters) {
  if (std::isfinite(millimeters)) {
    hole_.depth = millimeters;
    depth_ = Corrected(hole_).depth;
    end_ = End::kAtDepth;
    UpdatePreview();
  }
}

void ScrewTool::setInMiddle(bool value) {
  if (value != is_in_middle_) {
    is_in_middle_ = value;
    UpdatePreview();
  }
}

QString ScrewTool::summary() const {
  const UserSettings& user = UserSettings::Instance();
  const QString width = user.LengthText(hole_.width + hole_.allowance);
  if (!hasHead()) {
    return tr("With the allowance, the hole is %1 wide.").arg(width);
  }
  return tr("With the allowance, the hole is %1 wide, and %2 at the face.")
      .arg(width, user.LengthText(hole_.head_width + hole_.allowance));
}

std::optional<Feature> ScrewTool::FeatureAt(const PickedPlace& place) {
  if (place.hit.is_on_cut) {
    return std::nullopt;
  }
  const Scene& scene = *document_->scene();
  auto feature = features_.At(scene, place);
  constexpr double kSameDirection = 0.99;
  if (feature && feature->kind == Feature::Kind::kCircle && feature->uses_middle() &&
      std::abs(Dot(feature->direction, place.hit.normal)) > kSameDirection) {
    return feature;
  }
  return features_.At(scene, {place.hit, 0});
}

void ScrewTool::Hover(const std::optional<PickHit>& hit, double reach_mm) {
  if (!is_active_ || (!hit && !hovered_place_)) {
    return;
  }
  hovered_place_ = hit ? std::optional(PickedPlace{*hit, reach_mm}) : std::nullopt;
  hovered_ = hovered_place_ ? FeatureAt(*hovered_place_) : std::nullopt;
  emit changed();
}

void ScrewTool::Click(const PickHit& hit, double reach_mm) {
  if (!is_active_ || hit.is_on_cut) {
    return;
  }
  hovered_.reset();
  hovered_place_.reset();
  waiting_click_ = PickedPlace{hit, reach_mm};
  UseWaitingClick();
  emit changed();
}

void ScrewTool::UseWaitingClick() {
  if (!waiting_click_) {
    return;
  }
  const PickedPlace click = *waiting_click_;
  if (const auto feature = FeatureAt(click)) {
    waiting_click_.reset();
    Use(click.hit, *feature);
  } else if (!FeatureCache::MeshOf(*document_->scene(), click.hit)) {
    waiting_click_.reset();
  }
}

void ScrewTool::Use(const PickHit& hit, const Feature& feature) {
  const auto& objects = document_->scene()->objects;
  const auto object = std::ranges::find(objects, hit.instance.object, &Object::id);
  if (object == objects.end() || hit.part >= object->parts.size()) {
    return;
  }
  place_.reset();
  shift_x_ = 0;
  shift_y_ = 0;
  UpdatePreview();
  if (object->parts[hit.part].role != PartRole::kNormal) {
    problem_ = tr("That isn't printed. Click a face of the object itself.");
  } else if (!CanEditParts(*object)) {
    problem_ = tr("That object is locked.");
  } else if (feature.kind == Feature::Kind::kCircle) {
    place_ = Place{hit.instance, {feature.point, hit.normal}, feature.point};
  } else if (feature.kind == Feature::Kind::kFace) {
    place_ = Place{hit.instance, {hit.point, feature.direction}, MiddleOfFace(feature)};
  } else if (feature.kind == Feature::Kind::kRound) {
    // Straight to the axis, and not as the flat side that is there.
    const Vec3d from_middle = hit.point - feature.point;
    const Vec3d outward =
        Normalized(from_middle - feature.direction * Dot(from_middle, feature.direction));
    place_ =
        Place{hit.instance, {hit.point, outward * (Dot(outward, hit.normal) < 0 ? -1 : 1)}, {}};
  } else {
    place_ = Place{hit.instance, {hit.point, hit.normal}, {}};
  }
  if (place_) {
    UpdatePreview();
  }
  emit changed();
}

void ScrewTool::UpdatePreview() {
  preview_.reset();
  problem_.clear();
  if (!place_ || !document_) {
    emit changed();
    return;
  }
  ScrewPlace place = place_->clicked;
  if (is_in_middle_ && place_->middle) {
    place.point = *place_->middle;
  }
  place.point = ScrewToWorld(place).TransformPoint({shift_x_, shift_y_, 0});
  const Scene& scene = *document_->scene();
  const auto depths = DepthsAt(scene, place_->copy, place, hole_);
  if (!depths) {
    emit changed();
    return;
  }
  hole_.depth = depth_;
  if (end_ == End::kBehindObject) {
    hole_.depth = depths->all_mm;
  } else if (end_ == End::kBehindWall) {
    hole_.depth = depths->wall_mm.value_or(depths->all_mm);
    if (!depths->wall_mm) {
      problem_ = tr("No wall was found there, so the hole goes through the whole object.");
    }
  }
  hole_ = Corrected(hole_);
  if (hasHead() && problem_.isEmpty() && HeadDepth(hole_) >= hole_.depth) {
    problem_ = hole_.kind == ScrewHoleKind::kNut ? tr("The nut needs more depth than there is.")
                                                 : tr("The head needs more depth than there is.");
  }
  Part part;
  part.name = tr("Hole for %1").arg(size()).toStdString();
  part.role = PartRole::kNegative;
  part.mesh = MakeScrewHole(hole_);
  if (auto result = WithPartAdded(scene, place_->copy, std::move(part), ScrewToWorld(place))) {
    preview_ = std::make_shared<const Scene>(*std::move(result));
  }
  emit changed();
}

void ScrewTool::apply() {
  if (canApply()) {
    const ScenePtr result = preview_;
    document_->CommitPreview(tr("Add Screw Hole"), *result);
  }
}

}  // namespace mulciber
