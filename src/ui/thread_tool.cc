#include "thread_tool.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <utility>

#include "core/document/part_edit.h"
#include "core/document/place.h"
#include "core/geometry/screw_hole.h"
#include "user_settings.h"

namespace mulciber {
namespace {

QString NameOf(const ThreadSize& size) {
  return QString::fromUtf8(size.name.data(), static_cast<qsizetype>(size.name.size()));
}

}  // namespace

ThreadTool::ThreadTool(QObject* parent) : QObject(parent) {
  connect(&features_, &FeatureCache::ready, this, [this] {
    UseWaitingClick();
    if (hovered_place_ && !hovered_) {
      hovered_ = FeatureAt(*hovered_place_);
      emit changed();
    }
  });
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &ThreadTool::SettingsChanged);
  thread_.allowance = UserSettings::Instance().settings().hole_allowance.value;
}

void ThreadTool::setDocument(DocumentModel* document) {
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

void ThreadTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  Forget();
}

void ThreadTool::Forget() {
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

void ThreadTool::back() {
  if (place_ || waiting_click_) {
    Forget();
  } else {
    setActive(false);
  }
}

void ThreadTool::setOutside(bool outside) {
  if (outside != is_outside_) {
    is_outside_ = outside;
    // A hole can't get a thread outside, nor a pin one inside.
    if (isOnWall()) {
      Forget();
    }
    UpdatePreview();
  }
}

QStringList ThreadTool::sizes() const {
  QStringList result;
  for (const ThreadSize& size : ThreadSizes()) {
    result.append(NameOf(size));
  }
  return result;
}

QString ThreadTool::size() const {
  const auto sizes = ThreadSizes();
  const auto found = std::ranges::find_if(sizes, [this](const ThreadSize& size) {
    return size.width == thread_.width && size.pitch == thread_.pitch;
  });
  return found == sizes.end() ? QString() : NameOf(*found);
}

void ThreadTool::UseSize(std::size_t index) {
  const ThreadSize& size = ThreadSizes()[index];
  thread_.width = size.width;
  thread_.pitch = size.pitch;
}

void ThreadTool::setSize(const QString& name) {
  const auto index = sizes().indexOf(name);
  if (index >= 0) {
    UseSize(static_cast<std::size_t>(index));
    UpdatePreview();
  }
}

void ThreadTool::setWidth(double millimeters) {
  if (std::isfinite(millimeters) && millimeters != thread_.width) {
    thread_.width = millimeters;
    thread_ = Corrected(thread_);
    UpdatePreview();
  }
}

void ThreadTool::setPitch(double millimeters) {
  if (std::isfinite(millimeters) && millimeters != thread_.pitch) {
    thread_.pitch = millimeters;
    thread_ = Corrected(thread_);
    UpdatePreview();
  }
}

void ThreadTool::setAllowance(double millimeters) {
  if (std::isfinite(millimeters)) {
    UserSettings::Instance().setHoleAllowance(millimeters);
  }
}

void ThreadTool::SettingsChanged() {
  const double allowance = UserSettings::Instance().settings().hole_allowance.value;
  if (allowance != thread_.allowance) {
    thread_.allowance = allowance;
    UpdatePreview();
  } else {
    emit changed();  // The unit may be another one.
  }
}

void ThreadTool::setLeftHanded(bool value) {
  if (value != thread_.is_left_handed) {
    thread_.is_left_handed = value;
    UpdatePreview();
  }
}

void ThreadTool::setEnd(int end) {
  const auto chosen = static_cast<End>(std::clamp(end, 0, 2));
  if (chosen != end_) {
    end_ = chosen;
    UpdatePreview();
  }
}

void ThreadTool::setLength(double millimeters) {
  constexpr double kShortest = 0.5;
  constexpr double kLongest = 10000;
  if (std::isfinite(millimeters)) {
    length_ = std::clamp(millimeters, kShortest, kLongest);
    if (hasEnd()) {
      end_ = End::kAtLength;
    }
    UpdatePreview();
  }
}

void ThreadTool::setInMiddle(bool value) {
  if (value != is_in_middle_) {
    is_in_middle_ = value;
    UpdatePreview();
  }
}

void ThreadTool::setShiftX(double millimeters) {
  if (std::isfinite(millimeters) && millimeters != shift_x_) {
    shift_x_ = millimeters;
    UpdatePreview();
  }
}

void ThreadTool::setShiftY(double millimeters) {
  if (std::isfinite(millimeters) && millimeters != shift_y_) {
    shift_y_ = millimeters;
    UpdatePreview();
  }
}

QString ThreadTool::summary() const {
  const UserSettings& user = UserSettings::Instance();
  const double change = is_outside_ ? -thread_.allowance : thread_.allowance;
  const QString outer = user.LengthText(thread_.width + change);
  const QString inner = user.LengthText(CoreWidth(thread_.width, thread_.pitch) + change);
  QString text =
      is_outside_
          ? tr("With the allowance, the screw is %1 wide, and %2 in its grooves.").arg(outer, inner)
          : tr("With the allowance, the hole is %1 wide, and %2 in its grooves.").arg(inner, outer);
  constexpr double kFine = 0.9;
  if (thread_.pitch < kFine) {
    text += ' ' + tr("Most printers can't print such fine grooves.");
  }
  return text;
}

std::optional<Feature> ThreadTool::FeatureAt(const PickedPlace& place) {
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

void ThreadTool::Hover(const std::optional<PickHit>& hit, double reach_mm) {
  if (!is_active_ || (!hit && !hovered_place_)) {
    return;
  }
  hovered_place_ = hit ? std::optional(PickedPlace{*hit, reach_mm}) : std::nullopt;
  hovered_ = hovered_place_ ? FeatureAt(*hovered_place_) : std::nullopt;
  emit changed();
}

void ThreadTool::Click(const PickHit& hit, double reach_mm) {
  if (!is_active_ || hit.is_on_cut) {
    return;
  }
  hovered_.reset();
  hovered_place_.reset();
  waiting_click_ = PickedPlace{hit, reach_mm};
  UseWaitingClick();
  emit changed();
}

void ThreadTool::UseWaitingClick() {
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

void ThreadTool::Use(const PickHit& hit, const Feature& feature) {
  const Scene& scene = *document_->scene();
  const auto object = std::ranges::find(scene.objects, hit.instance.object, &Object::id);
  if (object == scene.objects.end() || hit.part >= object->parts.size()) {
    return;
  }
  Forget();
  if (object->parts[hit.part].role != PartRole::kNormal) {
    problem_ = tr("That isn't printed. Click the object itself, or cut its holes first.");
  } else if (!CanEditParts(*object)) {
    problem_ = tr("That object is locked.");
  } else if (feature.kind == Feature::Kind::kCircle) {
    place_ = Place{hit.instance,
                   {feature.point, hit.normal},
                   feature.point,
                   {},
                   std::numbers::pi * feature.radius * feature.radius};
  } else if (feature.kind == Feature::Kind::kFace) {
    place_ = Place{
        hit.instance, {hit.point, feature.direction}, MiddleOfFace(feature), {}, feature.area};
  } else if (const auto wall = FindRoundWall(scene, hit.instance, feature, hit.point)) {
    place_ = Place{hit.instance, wall->start, {}, wall, 0};
    is_outside_ = !wall->is_hole;
    UseSize(NearestThreadSize(wall->width, wall->is_hole));
  } else {
    problem_ = tr("Click a flat face, or the wall of a round hole or pin.");
  }
  if (place_) {
    UpdatePreview();
  }
  emit changed();
}

std::optional<ScrewPlace> ThreadTool::FitToFace(const Place& clicked) {
  // On a round surface it would only touch at one side, and much of it would hang in the air.
  constexpr double kLeastOfFace = 0.5;
  if (is_outside_ &&
      clicked.area < kLeastOfFace * std::numbers::pi * thread_.width * thread_.width / 4) {
    problem_ = tr("That face is too small for a screw of this size.");
    return std::nullopt;
  }
  ScrewPlace place = clicked.clicked;
  if (is_in_middle_ && clicked.middle) {
    place.point = *clicked.middle;
  }
  place.point = ScrewToWorld(place).TransformPoint({shift_x_, shift_y_, 0});
  if (is_outside_) {
    constexpr double kIntoFaceMm = 0.5;  // So that both are one.
    thread_.kind = ThreadKind::kRod;
    thread_.bottom = -kIntoFaceMm;
    thread_.top = length_;
  } else {
    thread_.kind = ThreadKind::kHole;
    thread_.top = 0;
    thread_.bottom = -length_;
    if (end_ != End::kAtLength) {
      const auto depths = DepthsAt(*document_->scene(), clicked.copy, place,
                                   {.width = thread_.width, .allowance = thread_.allowance});
      if (!depths) {
        return std::nullopt;
      }
      if (end_ == End::kBehindWall && !depths->wall_mm) {
        problem_ = tr("No wall was found there, so the hole goes through the whole object.");
      }
      thread_.bottom =
          -(end_ == End::kBehindWall ? depths->wall_mm.value_or(depths->all_mm) : depths->all_mm);
    }
  }
  thread_.is_open_at_top = true;
  thread_.is_open_at_bottom = false;
  return place;
}

std::optional<ScrewPlace> ThreadTool::FitToWall(const RoundWall& wall) {
  const double core = CoreWidth(thread_.width, thread_.pitch);
  if (wall.is_hole && wall.width >= thread_.width + thread_.allowance) {
    problem_ = tr("The hole is too wide for this size.");
    return std::nullopt;
  }
  if (!wall.is_hole && wall.width <= core - thread_.allowance) {
    problem_ = tr("The pin is too thin for this size.");
    return std::nullopt;
  }
  const bool is_all = end_ != End::kAtLength || length_ >= wall.length;
  thread_.kind = wall.is_hole ? ThreadKind::kHole : ThreadKind::kRing;
  thread_.top = 0;
  thread_.bottom = is_all ? -wall.length : -length_;
  thread_.is_open_at_top = wall.is_open_at_start;
  thread_.is_open_at_bottom = is_all && wall.is_open_at_end;
  constexpr double kAroundMm = 0.5;
  thread_.ring_width = std::max(wall.width, thread_.width) + kAroundMm;
  return wall.start;
}

void ThreadTool::UpdatePreview() {
  preview_.reset();
  problem_.clear();
  if (!place_ || !document_) {
    emit changed();
    return;
  }
  const std::optional<ScrewPlace> place =
      place_->wall ? FitToWall(*place_->wall) : FitToFace(*place_);
  if (place) {
    thread_ = Corrected(thread_);
    const QString name = size();
    Part part;
    part.name = (name.isEmpty() ? tr("Thread") : tr("Thread %1").arg(name)).toStdString();
    part.role = thread_.kind == ThreadKind::kRod ? PartRole::kNormal : PartRole::kNegative;
    part.mesh = MakeScrewThread(thread_);
    if (!part.mesh) {
      problem_ = tr("That thread has too many turns. Make it shorter, or type a larger pitch.");
    } else if (auto result = WithPartAdded(*document_->scene(), place_->copy, std::move(part),
                                           ScrewToWorld(*place))) {
      preview_ = std::make_shared<const Scene>(*std::move(result));
    }
  }
  emit changed();
}

void ThreadTool::apply() {
  if (canApply()) {
    const ScenePtr result = preview_;
    document_->CommitPreview(tr("Add Thread"), *result);
  }
}

}  // namespace mulciber
