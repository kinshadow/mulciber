#include "fit_tool.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "background.h"
#include "user_settings.h"

namespace mulciber {

FitTool::FitTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &FitTool::changed);
}

FitTool::~FitTool() { StopWork(); }

void FitTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &FitTool::Update);
    connect(document_, &DocumentModel::selectionChanged, this, &FitTool::Update);
    connect(document_, &DocumentModel::isolationChanged, this, &FitTool::Update);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void FitTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  pairs_.clear();
  overlaps_.reset();
  near_.reset();
  StopWork();
  if (active) {
    Update();
  } else {
    emit changed();
  }
}

void FitTool::setGap(double millimeters) {
  constexpr double kLargest = 100;
  const double gap = std::clamp(millimeters, 0.0, kLargest);
  if (std::isfinite(millimeters) && gap != gap_) {
    gap_ = gap;
    Update();
  }
}

void FitTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
}

void FitTool::Update() {
  if (!is_active_) {
    return;
  }
  StopWork();
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  const ScenePtr scene = document_->scene();
  const FitOptions options{
      .gap_mm = gap_, .selection = document_->selection(), .left_out = document_->Hidden(*scene)};
  RunInBackground<Result>(
      this,
      [work, scene, options] {
        return std::make_shared<const std::optional<std::vector<FitPair>>>(
            CheckFit(*scene, options, *work));
      },
      [this, work](const Result& result) { Receive(work, result); });
  emit changed();
}

void FitTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work != running_) {
    return;
  }
  running_.reset();
  pairs_.clear();
  std::vector<Facet> overlaps;
  std::vector<Facet> near_places;
  if (const auto& found = *result) {
    for (const FitPair& pair : *found) {
      std::vector<Facet>& to = pair.kind == FitPair::Kind::kOverlap ? overlaps : near_places;
      to.insert(to.end(), pair.surface.begin(), pair.surface.end());
      pairs_.push_back({.first = pair.first,
                        .second = pair.second,
                        .kind = pair.kind,
                        .distance_mm = pair.distance_mm,
                        .overlap_mm3 = pair.overlap_mm3,
                        .is_solid = pair.is_solid});
    }
  }
  const auto share = [](std::vector<Facet> facets) {
    return facets.empty() ? Surface()
                          : std::make_shared<const std::vector<Facet>>(std::move(facets));
  };
  overlaps_ = share(std::move(overlaps));
  near_ = share(std::move(near_places));
  emit changed();
}

QStringList FitTool::pairs() const {
  QStringList result;
  if (!document_) {
    return result;
  }
  const auto& objects = document_->scene()->objects;
  const auto name_of = [&objects](const InstanceId& id) {
    const auto object = std::ranges::find(objects, id.object, &Object::id);
    return object != objects.end() ? QString::fromStdString(object->name) : QString();
  };
  const UserSettings& user = UserSettings::Instance();
  for (const FitPair& pair : pairs_) {
    const QString first = name_of(pair.first);
    const QString second = name_of(pair.second);
    QString text;
    switch (pair.kind) {
      case FitPair::Kind::kOverlap:
        text = tr("%1 and %2 overlap by %3").arg(first, second, user.VolumeText(pair.overlap_mm3));
        break;
      case FitPair::Kind::kTouching:
        text = pair.is_solid ? tr("%1 and %2 touch").arg(first, second)
                             : tr("%1 and %2 touch or cross").arg(first, second);
        break;
      case FitPair::Kind::kNear:
        text = tr("%1 and %2 are %3 apart").arg(first, second, user.LengthText(pair.distance_mm));
        break;
    }
    result.append(pair.is_solid ? text : tr("%1 (one isn't closed)").arg(text));
  }
  return result;
}

int FitTool::overlapCount() const {
  return static_cast<int>(std::ranges::count(pairs_, FitPair::Kind::kOverlap, &FitPair::kind));
}

}  // namespace mulciber
