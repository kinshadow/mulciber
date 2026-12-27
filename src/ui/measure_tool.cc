#include "measure_tool.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "background.h"
#include "core/document/arrange.h"
#include "user_settings.h"

namespace mulciber {
namespace {

QString AngleText(double degrees) {
  return MeasureTool::tr("%1°").arg(UserSettings::FormatNumber(degrees, 1));
}

QString AreaText(double square_mm) {
  const UserSettings& user = UserSettings::Instance();
  if (user.settings().units == LengthUnit::kInches) {
    return MeasureTool::tr("%1 in²").arg(UserSettings::FormatNumber(square_mm / (25.4 * 25.4), 3));
  }
  return square_mm < 1000
             ? MeasureTool::tr("%1 mm²").arg(UserSettings::FormatNumber(square_mm, 2))
             : MeasureTool::tr("%1 cm²").arg(UserSettings::FormatNumber(square_mm / 100, 2));
}

QString VolumeText(double cubic_mm) {
  const UserSettings& user = UserSettings::Instance();
  if (user.settings().units == LengthUnit::kInches) {
    return MeasureTool::tr("%1 in³").arg(
        UserSettings::FormatNumber(cubic_mm / (25.4 * 25.4 * 25.4), 3));
  }
  return cubic_mm < 1000
             ? MeasureTool::tr("%1 mm³").arg(UserSettings::FormatNumber(cubic_mm, 2))
             : MeasureTool::tr("%1 cm³").arg(UserSettings::FormatNumber(cubic_mm / 1000, 2));
}

QString LengthText(double millimeters) { return UserSettings::Instance().LengthText(millimeters); }

}  // namespace

MeasureTool::MeasureTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &MeasureTool::changed);
  connect(&features_, &FeatureCache::ready, this, &MeasureTool::FeaturesReady);
}

MeasureTool::~MeasureTool() { StopMeasuring(); }

void MeasureTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &MeasureTool::DocumentChanged);
    connect(document_, &DocumentModel::isolationChanged, this, &MeasureTool::clear);
    connect(document_, &DocumentModel::originChanged, this, &MeasureTool::changed);
    connect(document_, &DocumentModel::selectionBoundsChanged, this, &MeasureTool::UpdateAmounts);
    connect(document_, &DocumentModel::selectionChanged, this, &MeasureTool::UpdateAmounts);
    connect(document_, &DocumentModel::meshesChecked, this, &MeasureTool::UpdateAmounts);
  }
  emit documentChanged();
}

void MeasureTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  features_.Clear();
  UpdateAmounts();
  clear();
}

void MeasureTool::setTarget(int target) {
  const auto chosen = static_cast<Target>(std::clamp(target, 0, 2));
  if (chosen != target_) {
    // What was clicked stays, so that a corner can be measured to a whole object.
    target_ = chosen;
    hovered_.reset();
    hovered_place_.reset();
    waiting_clicks_.clear();
    emit changed();
  }
}

void MeasureTool::clear() {
  StopMeasuring();
  clicked_.clear();
  owners_.clear();
  moving_ = 1;
  measurement_.reset();
  hovered_.reset();
  hovered_place_.reset();
  waiting_clicks_.clear();
  emit changed();
}

void MeasureTool::DocumentChanged() {
  if (!is_active_) {
    return;
  }
  features_.KeepOnly(*document_->scene());
  UpdateAmounts();
  clear();
}

void MeasureTool::UpdateAmounts() {
  amounts_.reset();
  is_closed_ = true;
  if (is_active_ && !document_->selection().empty()) {
    const Scene& scene = *document_->scene();
    const auto& reports = document_->reports();
    amounts_ = MeasureAmounts(scene, document_->selection());
    for (const Object& object : scene.objects) {
      const bool is_selected = std::ranges::any_of(
          document_->selection(), [&](const InstanceId& id) { return id.object == object.id; });
      for (const Part& part : object.parts) {
        if (!is_selected || !reports || part.role != PartRole::kNormal) {
          continue;
        }
        const auto report = reports->find(part.mesh);
        is_closed_ =
            is_closed_ && (report == reports->end() ||
                           (report->second->holes.empty() && report->second->misfacing_edges == 0));
      }
    }
  }
  emit changed();
}

std::optional<MeasuredThing> MeasureTool::ThingAt(const PickedPlace& place) {
  const Scene& scene = *document_->scene();
  const PickHit& hit = place.hit;
  if (target_ == Target::kObjects) {
    return MeasuredThing{{}, hit.instance};
  }
  if (hit.is_on_cut) {
    Feature point;
    point.point = hit.point;
    point.surface = {{hit.point, hit.point, hit.point}};
    return MeasuredThing{point, {}};
  }
  const auto feature = features_.At(scene, place, target_ == Target::kPoints);
  return feature ? std::optional(MeasuredThing{*feature, {}}) : std::nullopt;
}

void MeasureTool::FeaturesReady() {
  UseWaitingClicks();
  if (hovered_place_ && !hovered_) {
    hovered_ = ThingAt(*hovered_place_);
  }
  emit changed();
}

void MeasureTool::Hover(const std::optional<PickHit>& hit, double reach_mm) {
  if (!is_active_ || (!hit && !hovered_place_)) {
    return;
  }
  hovered_place_ = hit ? std::optional(PickedPlace{*hit, reach_mm}) : std::nullopt;
  hovered_ = hovered_place_ ? ThingAt(*hovered_place_) : std::nullopt;
  emit changed();
}

void MeasureTool::Click(const PickHit& hit, double reach_mm) {
  if (!is_active_) {
    return;
  }
  hovered_.reset();
  hovered_place_.reset();
  waiting_clicks_.push_back({hit, reach_mm});
  UseWaitingClicks();
  emit changed();
}

void MeasureTool::UseWaitingClicks() {
  while (!waiting_clicks_.empty()) {
    const PickedPlace& place = waiting_clicks_.front();
    if (const auto thing = ThingAt(place)) {
      Add(*thing, place.hit.instance);
    } else if (FeatureCache::MeshOf(*document_->scene(), place.hit)) {
      return;
    }
    waiting_clicks_.erase(waiting_clicks_.begin());
  }
}

void MeasureTool::Add(const MeasuredThing& thing, const InstanceId& owner) {
  if (clicked_.size() == 1) {
    // The second click of a double click measures nothing.
    const MeasuredThing& other = clicked_.front();
    if (thing.object ? thing.object == other.object
                     : !other.object && thing.feature.kind == other.feature.kind &&
                           thing.feature.outline == other.feature.outline &&
                           Length(thing.feature.point - other.feature.point) < 1e-6) {
      return;
    }
  } else {
    StopMeasuring();
    clicked_.clear();
    owners_.clear();
    moving_ = 1;
    measurement_.reset();
  }
  clicked_.push_back(thing);
  owners_.push_back(owner);
  if (clicked_.size() == 2) {
    StartMeasuring();
  }
}

void MeasureTool::StartMeasuring() {
  const auto stop = std::make_shared<std::atomic<bool>>(false);
  running_ = stop;
  RunInBackground<std::optional<Measurement>>(
      this,
      [stop, scene = document_->scene(), first = clicked_[0], second = clicked_[1]] {
        return MeasureBetween(*scene, first, second, [&stop] { return stop->load(); });
      },
      [this, stop](const std::optional<Measurement>& result) {
        if (stop == running_) {
          running_.reset();
          measurement_ = result;
          emit changed();
        }
      });
}

void MeasureTool::StopMeasuring() {
  if (running_) {
    *running_ = true;
    running_.reset();
  }
}

std::optional<NearestPoints> MeasureTool::line() const {
  return measurement_ ? std::optional(measurement_->nearest) : std::nullopt;
}

QString MeasureTool::PositionText(const Vec3d& point) const {
  // From where all numbers begin.
  const Vec3d place = point - document_->ZeroNear(point);
  const UserSettings& user = UserSettings::Instance();
  return tr("%1, %2, %3 %4")
      .arg(user.LengthNumber(place.x), user.LengthNumber(place.y), user.LengthNumber(place.z),
           user.unitName());
}

QString MeasureTool::Describe(const MeasuredThing& thing) const {
  if (thing.object) {
    const auto& objects = document_->scene()->objects;
    const auto object = std::ranges::find(objects, thing.object->object, &Object::id);
    return object != objects.end() ? tr("“%1”").arg(QString::fromStdString(object->name))
                                   : QString();
  }
  const Feature& feature = thing.feature;
  const QString diameter = LengthText(feature.radius * 2);
  switch (feature.kind) {
    case Feature::Kind::kPoint:
      return tr("Point at %1").arg(PositionText(feature.point));
    case Feature::Kind::kCorner:
      return tr("Corner at %1").arg(PositionText(feature.point));
    case Feature::Kind::kEdge:
      return tr("Edge, %1 long").arg(LengthText(feature.length));
    case Feature::Kind::kFace:
      return tr("Face, %1").arg(AreaText(feature.area));
    case Feature::Kind::kCircle:
      return feature.uses_middle() ? tr("Circle, diameter %1").arg(diameter)
                                   : tr("Round edge, radius %1").arg(LengthText(feature.radius));
    case Feature::Kind::kRound:
      if (!feature.uses_middle()) {
        return tr("Rounded corner, radius %1").arg(LengthText(feature.radius));
      }
      return feature.is_hole
                 ? tr("Hole, diameter %1, %2 deep").arg(diameter, LengthText(feature.length))
                 : tr("Cylinder, diameter %1, %2 long").arg(diameter, LengthText(feature.length));
  }
  return {};
}

QStringList MeasureTool::things() const {
  QStringList result;
  if (document_) {
    for (const MeasuredThing& thing : clicked_) {
      result.append(Describe(thing));
    }
  }
  return result;
}

QString MeasureTool::distance() const {
  return measurement_ ? LengthText(measurement_->nearest.Distance()) : QString();
}

QStringList MeasureTool::names() const {
  if (!measurement_) {
    return {};
  }
  QStringList result = {tr("Distance"), tr("Left to right"), tr("Front to back"),
                        tr("Up and down")};
  if (measurement_->between_planes_mm) {
    result.append(tr("Between the planes"));
  }
  if (measurement_->angle_degrees) {
    result.append(tr("Angle"));
  }
  return result;
}

QStringList MeasureTool::values() const {
  if (!measurement_) {
    return {};
  }
  const Vec3d along = measurement_->nearest.on_second - measurement_->nearest.on_first;
  QStringList result = {distance(), LengthText(std::abs(along.x)), LengthText(std::abs(along.y)),
                        LengthText(std::abs(along.z))};
  if (measurement_->between_planes_mm) {
    result.append(LengthText(*measurement_->between_planes_mm));
  }
  if (measurement_->angle_degrees) {
    result.append(AngleText(*measurement_->angle_degrees));
  }
  return result;
}

std::optional<Vec3d> MeasureTool::DirectionToMove() const {
  if (!measurement_ || clicked_.size() != 2 || owners_[0] == owners_[1]) {
    return std::nullopt;
  }
  const auto& objects = document_->scene()->objects;
  const auto object = std::ranges::find(objects, owners_[moving_].object, &Object::id);
  if (object == objects.end() || owners_[moving_].index >= object->instances.size() ||
      object->instances[owners_[moving_].index].is_locked) {
    return std::nullopt;
  }
  const NearestPoints& nearest = measurement_->nearest;
  const Vec3d from_first = nearest.on_second - nearest.on_first;
  const double sign = moving_ == 1 ? 1 : -1;
  if (measurement_->between_planes_mm) {
    const Vec3d& normal = clicked_[1 - moving_].feature.direction;
    const double side = Dot(normal, from_first * sign);
    // In one plane, it moves out of the face that stays.
    return side < 0 ? normal * -1 : normal;
  }
  constexpr double kTouching = 1e-6;
  const double distance = nearest.Distance();
  return distance > kTouching ? std::optional(from_first * (sign / distance)) : std::nullopt;
}

QString MeasureTool::movingName() const {
  if (!DirectionToMove()) {
    return {};
  }
  const auto& objects = document_->scene()->objects;
  const auto object = std::ranges::find(objects, owners_[moving_].object, &Object::id);
  return QString::fromStdString(object->name);
}

double MeasureTool::movableDistance() const {
  return measurement_ ? measurement_->between_planes_mm.value_or(measurement_->nearest.Distance())
                      : 0;
}

void MeasureTool::swapMoving() {
  moving_ = 1 - moving_;
  emit changed();
}

void MeasureTool::moveTo(double millimeters) {
  const auto direction = DirectionToMove();
  if (!direction || !std::isfinite(millimeters) || millimeters < 0) {
    return;
  }
  const double change = millimeters - movableDistance();
  constexpr double kNothing = 1e-9;
  if (std::abs(change) < kNothing) {
    return;
  }
  const Vec3d movement = *direction * change;
  std::vector<MeasuredThing> clicked = clicked_;
  const std::vector<InstanceId> owners = owners_;
  const std::size_t moving = moving_;
  document_->SetSelection({owners[moving]});
  const ScenePtr before = document_->scene();
  document_->TransformSelection(Matrix4::Translation(movement), tr("Move to Distance"));
  if (document_->scene() == before) {
    return;
  }
  // Changing the document has cleared all of this.
  Feature& feature = clicked[moving].feature;
  feature.point = feature.point + movement;
  for (auto& line : feature.outline) {
    for (Vec3d& point : line) {
      point = point + movement;
    }
  }
  for (Facet& facet : feature.surface) {
    for (Vec3d& corner : facet) {
      corner = corner + movement;
    }
  }
  clicked_ = std::move(clicked);
  owners_ = owners;
  moving_ = moving;
  StartMeasuring();
  emit changed();
}

QString MeasureTool::selectionText() const {
  const std::optional<Bounds> bounds = document_ ? document_->selection_bounds() : std::nullopt;
  if (!amounts_ || !bounds) {
    return {};
  }
  const UserSettings& user = UserSettings::Instance();
  const Vec3d size = bounds->size();
  const QString volume =
      !is_closed_ ? tr("volume unknown, since it isn't closed")
      : amounts_->has_negative_parts
          ? tr("volume %1 before negative parts").arg(VolumeText(amounts_->volume_mm3))
          : tr("volume %1").arg(VolumeText(amounts_->volume_mm3));
  return tr("Selected: %1 × %2 × %3 %4, %5, surface %6")
      .arg(user.LengthNumber(size.x), user.LengthNumber(size.y), user.LengthNumber(size.z),
           user.unitName(), volume, AreaText(amounts_->area_mm2));
}

}  // namespace mulciber
