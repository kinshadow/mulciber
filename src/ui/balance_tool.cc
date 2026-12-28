#include "balance_tool.h"

#include <algorithm>
#include <utility>

#include "background.h"
#include "core/document/organize.h"
#include "user_settings.h"

namespace mulciber {
namespace {

bool Falls(const BalanceTool::Entry& entry) { return entry.balance && entry.balance->falls(); }

}  // namespace

BalanceTool::BalanceTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &BalanceTool::changed);
}

BalanceTool::~BalanceTool() { StopWork(); }

void BalanceTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &BalanceTool::Update);
    connect(document_, &DocumentModel::selectionChanged, this, &BalanceTool::Update);
    connect(document_, &DocumentModel::isolationChanged, this, &BalanceTool::Update);
    connect(document_, &DocumentModel::originChanged, this, &BalanceTool::Update);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void BalanceTool::setActive(bool active) {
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

void BalanceTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
}

void BalanceTool::Update() {
  if (!is_active_) {
    return;
  }
  StopWork();
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  ground_ = document_->GroundHeight();
  const ScenePtr scene = document_->scene();
  Selection chosen = document_->selection();
  if (chosen.empty()) {
    chosen = AllCopies(*scene);
    for (const InstanceId& id : document_->Hidden(*scene)) {
      chosen.erase(id);
    }
  }
  RunInBackground<Result>(
      this,
      [work, scene, chosen, ground = ground_] {
        std::vector<Entry> entries;
        for (const Object& object : scene->objects) {
          for (std::size_t i = 0; i < object.instances.size() && !work->is_canceled(); ++i) {
            const InstanceId id{object.id, i};
            if (chosen.contains(id)) {
              entries.push_back({id, FindBalance(object, scene->WorldTransform(object.instances[i]),
                                                 ground, *work)});
            }
          }
        }
        std::ranges::stable_partition(entries, Falls);
        return std::make_shared<const std::vector<Entry>>(std::move(entries));
      },
      [this, work](const Result& result) { Receive(work, result); });
  emit changed();
}

void BalanceTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work == running_) {
    running_.reset();
    entries_ = *result;
    emit changed();
  }
}

QString BalanceTool::Describe(const Entry& entry) const {
  const auto& objects = document_->scene()->objects;
  const auto object = std::ranges::find(objects, entry.id.object, &Object::id);
  const QString name = object != objects.end() ? QString::fromStdString(object->name) : QString();
  if (!entry.balance) {
    return tr("%1 isn't closed, so its weight isn't known").arg(name);
  }
  const Balance& balance = *entry.balance;
  if (!balance.is_on_ground) {
    return tr("%1 doesn't stand on the ground").arg(name);
  }
  if (balance.falls()) {
    return tr("%1 would fall over").arg(name);
  }
  constexpr double kShaky = 10;
  const QString text = balance.lean_degrees < kShaky
                           ? tr("%1 stands badly, and falls if it leans by %2°")
                           : tr("%1 stands, and falls if it leans by %2°");
  return text.arg(name, UserSettings::FormatNumber(balance.lean_degrees, 1));
}

QStringList BalanceTool::lines() const {
  QStringList result;
  if (document_) {
    for (const Entry& entry : entries_) {
      result.append(Describe(entry));
    }
    const std::optional<Balance> only =
        entries_.size() == 1 ? entries_.front().balance : std::nullopt;
    if (only) {
      const Vec3d& center = only->center;
      const Vec3d place =
          document_->ZeroFrameNear(center).Inverse().value_or(Matrix4()).TransformPoint(center);
      const UserSettings& user = UserSettings::Instance();
      result.append(tr("Center of mass at %1, %2, %3 %4")
                        .arg(user.LengthNumber(place.x), user.LengthNumber(place.y),
                             user.LengthNumber(place.z), user.unitName()));
    }
  }
  return result;
}

int BalanceTool::fallingCount() const {
  return static_cast<int>(std::ranges::count_if(entries_, Falls));
}

}  // namespace mulciber
