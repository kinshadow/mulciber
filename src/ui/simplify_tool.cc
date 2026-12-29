#include "simplify_tool.h"

#include <QLocale>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

#include "background.h"
#include "core/document/part_edit.h"
#include "user_settings.h"

namespace mulciber {
namespace {

QString TextOf(SimplifyError error) {
  switch (error) {
    case SimplifyError::kOutOfMemory:
      return SimplifyTool::tr("There isn't enough memory for this.");
    case SimplifyError::kNotInThisBuild:
      return SimplifyTool::tr("This build of the app can't simplify.");
    default:
      return SimplifyTool::tr("This couldn't be simplified.");
  }
}

QString CountText(std::size_t count) { return QLocale().toString(static_cast<qulonglong>(count)); }

}  // namespace

SimplifyTool::SimplifyTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &SimplifyTool::changed);
}

SimplifyTool::~SimplifyTool() { StopWork(); }

void SimplifyTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &SimplifyTool::Restart);
    connect(document_, &DocumentModel::selectionChanged, this, &SimplifyTool::Restart);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void SimplifyTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  Restart();
  emit changed();
}

void SimplifyTool::Restart() {
  if (!is_active_ && objects_.empty()) {
    return;
  }
  StopWork();
  objects_.clear();
  result_.reset();
  problem_.clear();
  if (is_active_) {
    std::set<ObjectId> objects;
    for (const InstanceId& copy : document_->selection()) {
      objects.insert(copy.object);
    }
    if (objects.empty()) {
      problem_ = tr("Select one or more objects.");
    }
    objects_.assign(objects.begin(), objects.end());
    const std::size_t half = CountTriangles(*document_->scene(), objects_) / 2;
    count_ = static_cast<int>(
        std::min<std::size_t>(half, static_cast<std::size_t>(std::numeric_limits<int>::max())));
    Start();
  }
  emit changed();
}

void SimplifyTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
  if (timer_ != 0) {
    killTimer(timer_);
    timer_ = 0;
  }
  SetProgress(1);
}

void SimplifyTool::SetProgress(double progress) {
  if (progress != progress_) {
    progress_ = progress;
    emit progressChanged();
  }
}

void SimplifyTool::timerEvent(QTimerEvent* /*event*/) {
  if (running_) {
    SetProgress(running_->fraction());
  }
}

void SimplifyTool::setByCount(bool by_count) {
  if (by_count != by_count_) {
    by_count_ = by_count;
    Start();
    emit changed();
  }
}

void SimplifyTool::setChange(double millimeters) {
  constexpr double kSmallest = 0.0001;
  constexpr double kLargest = 1000;
  const double change = std::clamp(millimeters, kSmallest, kLargest);
  if (!std::isfinite(millimeters) || change == change_mm_) {
    return;
  }
  change_mm_ = change;
  if (!by_count_) {
    Start();
  }
  emit changed();
}

void SimplifyTool::setCount(int count) {
  constexpr int kFewest = 4;
  count = std::max(count, kFewest);
  if (count == count_) {
    return;
  }
  count_ = count;
  if (by_count_) {
    Start();
  }
  emit changed();
}

void SimplifyTool::Start() {
  StopWork();
  result_.reset();
  if (objects_.empty()) {
    return;
  }
  problem_.clear();
  const ScenePtr scene = document_->scene();
  if (std::ranges::any_of(scene->objects, [this](const Object& object) {
        return std::ranges::find(objects_, object.id) != objects_.end() && !CanEditParts(object);
      })) {
    problem_ = tr("A copy of an object is locked.");
    return;
  }
  SimplifyRequest request{.objects = objects_, .ground_mm = document_->GroundHeight()};
  if (by_count_) {
    request.triangles = static_cast<std::size_t>(count_);
  } else {
    request.most_mm = change_mm_;
  }
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  SetProgress(0);
  constexpr int kInterval = 100;
  timer_ = startTimer(kInterval);
  RunInBackground<Result>(
      this,
      [work, scene, request = std::move(request)] {
        MemoryBudget memory;
        return std::make_shared<const std::variant<SimplifiedObjects, SimplifyError>>(
            SimplifyObjects(*scene, request, *work, memory));
      },
      [this, work](const Result& result) { Receive(work, result); });
}

void SimplifyTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work != running_) {
    return;
  }
  StopWork();
  if (const auto* error = std::get_if<SimplifyError>(result.get())) {
    problem_ = TextOf(*error);
  } else {
    result_ =
        std::shared_ptr<const SimplifiedObjects>(result, &std::get<SimplifiedObjects>(*result));
  }
  emit changed();
}

QString SimplifyTool::summary() const {
  if (!result_) {
    return {};
  }
  const QString kept = result_->kept_for_colors == 0
                           ? QString()
                           : ' ' + tr("%1 of them stay, to keep the lines between colors.")
                                       .arg(CountText(result_->kept_for_colors));
  if (result_->after == result_->before) {
    return tr("Nothing to take out of these %1 triangles.").arg(CountText(result_->before)) + kept;
  }
  return tr("From %1 to %2 triangles. The surface moves by up to %3.")
             .arg(CountText(result_->before), CountText(result_->after),
                  UserSettings::Instance().SmallLengthText(result_->change_mm)) +
         kept;
}

ScenePtr SimplifyTool::preview() const {
  return result_ && result_->after != result_->before ? ScenePtr(result_, &result_->scene)
                                                      : nullptr;
}

void SimplifyTool::apply() {
  if (const ScenePtr result = preview()) {
    setActive(false);
    document_->CommitPreview(tr("Simplify"), *result);
  }
}

}  // namespace mulciber
