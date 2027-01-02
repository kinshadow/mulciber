#include "thin_wall_tool.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <utility>

#include "background.h"
#include "core/document/organize.h"
#include "user_settings.h"

namespace mulciber {

ThinWallTool::ThinWallTool(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::changed, this, [this] {
    if (UserSettings::Instance().thinWall() != limit_mm_) {
      Update();
    } else {
      emit changed();  // The unit may be another one.
    }
  });
}

ThinWallTool::~ThinWallTool() { StopWork(); }

void ThinWallTool::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  setActive(false);
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &ThinWallTool::Update);
    connect(document_, &DocumentModel::isolationChanged, this, &ThinWallTool::Update);
    connect(document_, &DocumentModel::opened, this, [this] { setActive(false); });
  }
  emit documentChanged();
}

void ThinWallTool::setActive(bool active) {
  if (active == is_active_ || (active && !document_)) {
    return;
  }
  is_active_ = active;
  entries_ = std::make_shared<const Entries>();
  places_ = nullptr;
  StopWork();
  if (active) {
    Update();
  } else {
    emit changed();
  }
}

void ThinWallTool::StopWork() {
  if (running_) {
    running_->Cancel();
    running_.reset();
  }
}

void ThinWallTool::Update() {
  if (!is_active_) {
    return;
  }
  StopWork();
  places_ = nullptr;  // They may be somewhere else now.
  limit_mm_ = UserSettings::Instance().thinWall();
  const auto work = std::make_shared<SolidProgress>();
  running_ = work;
  const ScenePtr scene = document_->scene();
  Selection chosen = AllCopies(*scene);
  for (const InstanceId& id : document_->Hidden(*scene)) {
    chosen.erase(id);
  }
  RunInBackground<Result>(
      this,
      [work, scene, chosen, limit = limit_mm_, known = entries_] {
        Entries entries;
        for (const Object& object : scene->objects) {
          for (std::size_t i = 0; i < object.instances.size() && !work->is_canceled(); ++i) {
            const InstanceId id{object.id, i};
            if (!chosen.contains(id)) {
              continue;
            }
            Matrix4 turned = scene->WorldTransform(object.instances[i]);
            const Vec3d origin = turned.TransformPoint({});
            for (std::size_t row = 0; row < 3; ++row) {
              turned.at(row, 3) = 0;
            }
            Entry entry{id, object.parts, turned, limit, nullptr, origin};
            const auto is_same = [&entry](const Entry& other) {
              return other.limit_mm == entry.limit_mm && other.turned == entry.turned &&
                     other.parts == entry.parts;
            };
            if (const auto same = std::ranges::find_if(*known, is_same); same != known->end()) {
              entry.walls = same->walls;
            } else if (const auto copy = std::ranges::find_if(entries, is_same);
                       copy != entries.end()) {
              entry.walls = copy->walls;
            } else if (auto found = FindThinWalls(object, turned, limit, *work)) {
              entry.walls = std::make_shared<const ThinWalls>(*std::move(found));
            } else {
              continue;
            }
            entries.push_back(std::move(entry));
          }
        }
        return std::make_shared<const Entries>(std::move(entries));
      },
      [this, work](const Result& result) { Receive(work, result); });
  emit changed();
}

void ThinWallTool::Receive(const std::shared_ptr<SolidProgress>& work, const Result& result) {
  if (work != running_) {
    return;
  }
  running_.reset();
  entries_ = result;
  auto places = std::make_shared<std::vector<Facet>>();
  for (const Entry& entry : *entries_) {
    for (const Facet& facet : entry.walls->places) {
      places->push_back(
          {facet[0] + entry.origin, facet[1] + entry.origin, facet[2] + entry.origin});
    }
  }
  places_ = places->empty() ? nullptr : std::move(places);
  emit changed();
}

QStringList ThinWallTool::lines() const {
  if (!document_) {
    return {};
  }
  const UserSettings& user = UserSettings::Instance();
  struct Row {
    double thinnest = 0;
    QString text;
  };
  std::vector<Row> rows;
  const auto& objects = document_->scene()->objects;
  for (const Entry& entry : *entries_) {
    const auto object = std::ranges::find(objects, entry.id.object, &Object::id);
    if (!entry.walls->places.empty() && object != objects.end()) {
      rows.push_back({entry.walls->thinnest_mm,
                      //: %1 is an object, %2 a length, and %3 an area.
                      tr("%1: down to %2, over %3")
                          .arg(QString::fromStdString(object->name),
                               user.SmallLengthText(entry.walls->thinnest_mm),
                               user.AreaText(entry.walls->area_mm2))});
    }
  }
  std::ranges::stable_sort(rows, std::less(), &Row::thinnest);
  QStringList result;
  result.reserve(static_cast<qsizetype>(rows.size()));
  for (const Row& row : rows) {
    result.append(row.text);
  }
  return result;
}

}  // namespace mulciber
