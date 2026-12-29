#include "overhang_tool.h"

#include <algorithm>
#include <functional>
#include <utility>

#include "background.h"
#include "core/document/organize.h"
#include "user_settings.h"

namespace mulciber {

OverhangTool::OverhangTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &OverhangTool::changed);
}

OverhangTool::~OverhangTool() { StopWork(); }

void OverhangTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &OverhangTool::Update);
    connect(document_, &DocumentModel::isolationChanged, this, &OverhangTool::Update);
    connect(document_, &DocumentModel::originChanged, this, &OverhangTool::Update);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void OverhangTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  entries_.clear();
  StopWork();
  if (active) {
    Update();
  } else {
    emit changed();
  }
}

void OverhangTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
}

void OverhangTool::Update() {
  if (!is_active_) {
    return;
  }
  StopWork();
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  const ScenePtr scene = document_->scene();
  Selection chosen = AllCopies(*scene);
  for (const InstanceId& id : document_->Hidden(*scene)) {
    chosen.erase(id);
  }
  RunInBackground<Result>(
      this,
      [work, scene, chosen, ground = document_->GroundHeight()] {
        std::vector<Entry> entries;
        for (const Object& object : scene->objects) {
          for (std::size_t i = 0; i < object.instances.size() && !work->is_canceled(); ++i) {
            const InstanceId id{object.id, i};
            if (chosen.contains(id)) {
              if (auto found = FindOverhangs(object, scene->WorldTransform(object.instances[i]),
                                             ground, *work)) {
                entries.push_back({id, *std::move(found)});
              }
            }
          }
        }
        return std::make_shared<const std::vector<Entry>>(std::move(entries));
      },
      [this, work](const Result& result) { Receive(work, result); });
  emit changed();
}

void OverhangTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work == running_) {
    running_.reset();
    entries_ = *result;
    emit changed();
  }
}

QStringList OverhangTool::lines() const {
  if (!document_) {
    return {};
  }
  const UserSettings& user = UserSettings::Instance();
  struct Row {
    double area = 0;
    QString text;
  };
  std::vector<Row> rows;
  const auto& objects = document_->scene()->objects;
  for (const Entry& entry : entries_) {
    // Less than this is only rounding.
    constexpr double kLeastArea = 0.01;
    const double area = entry.overhangs.AreaFlatterThan(user.overhangAngle());
    const auto object = std::ranges::find(objects, entry.id.object, &Object::id);
    if (area >= kLeastArea && object != objects.end()) {
      rows.push_back(
          {area, tr("%1: %2").arg(QString::fromStdString(object->name), user.AreaText(area))});
    }
  }
  std::ranges::stable_sort(rows, std::greater(), &Row::area);
  QStringList result;
  for (const Row& row : rows) {
    result.append(row.text);
  }
  return result;
}

}  // namespace mulciber
