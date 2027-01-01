#include "object_change_tool.h"

#include <algorithm>
#include <set>
#include <utility>

#include "background.h"
#include "core/document/part_edit.h"
#include "user_settings.h"

namespace mulciber {

ObjectChangeTool::ObjectChangeTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &ObjectChangeTool::changed);
}

ObjectChangeTool::~ObjectChangeTool() { StopWork(); }

void ObjectChangeTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &ObjectChangeTool::Restart);
    connect(document_, &DocumentModel::selectionChanged, this, &ObjectChangeTool::Restart);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void ObjectChangeTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  Restart();
  emit changed();
}

void ObjectChangeTool::Restart() {
  if (!is_active_ && objects_.empty() && !worksWithoutObjects()) {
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
    if (objects.empty() && !worksWithoutObjects()) {
      problem_ = tr("Select one or more objects.");
    }
    objects_.assign(objects.begin(), objects.end());
    ObjectsChanged();
    Start();
  }
  emit changed();
}

void ObjectChangeTool::StopWork() {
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

void ObjectChangeTool::SetProgress(double progress) {
  if (progress != progress_) {
    progress_ = progress;
    emit progressChanged();
  }
}

void ObjectChangeTool::timerEvent(QTimerEvent* /*event*/) {
  if (running_) {
    SetProgress(running_->fraction());
  }
}

void ObjectChangeTool::Start() {
  StopWork();
  result_.reset();
  if (!is_active_ || (objects_.empty() && !worksWithoutObjects())) {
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
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  SetProgress(0);
  constexpr int kInterval = 100;
  timer_ = startTimer(kInterval);
  RunInBackground<Result>(
      this, [work, scene, job = MakeJob()] { return job(*scene, *work); },
      [this, work](const Result& result) { Receive(work, result); });
}

void ObjectChangeTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work != running_) {
    return;
  }
  StopWork();
  if (const auto* error = std::get_if<ObjectChangeError>(&result)) {
    problem_ = TextOf(*error);
  } else if (const auto* text = std::get_if<QString>(&result)) {
    problem_ = *text;
  } else {
    result_ = std::get<std::shared_ptr<const ChangedObjects>>(result);
  }
  emit changed();
}

ScenePtr ObjectChangeTool::preview() const {
  return result_ && result_->is_changed ? ScenePtr(result_, &result_->scene) : nullptr;
}

void ObjectChangeTool::apply() {
  if (canApply()) {
    const std::shared_ptr<const ChangedObjects> result = result_;
    setActive(false);
    Commit(*result);
  }
}

void ObjectChangeTool::Commit(const ChangedObjects& result) {
  document_->CommitPreview(name(), result.scene);
}

}  // namespace mulciber
