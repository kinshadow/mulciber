#include "object_list_model.h"

#include <QStringList>
#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

#include "core/document/plates.h"
#include "core/geometry/mesh_check.h"
#include "core/input/input_map.h"
#include "view_colors.h"

namespace mulciber {
namespace {

QString RoleName(PartRole role) {
  switch (role) {
    case PartRole::kNormal:
      return {};
    case PartRole::kNegative:
      return ObjectListModel::tr("Hole (negative part)");
    case PartRole::kModifier:
      return ObjectListModel::tr("Modifier");
    case PartRole::kSupportBlocker:
      return ObjectListModel::tr("Support blocker");
    case PartRole::kSupportEnforcer:
      return ObjectListModel::tr("Support enforcer");
  }
  return {};
}

// What is wrong with some parts together.
struct Faults {
  std::size_t holes = 0;
  std::size_t crowded_edges = 0;
  bool is_misfacing = false;
  bool has_duplicates = false;
  bool has_crossings = false;

  void Add(const MeshReport& report) {
    holes += report.holes.size();
    crowded_edges += report.crowded_edges.size();
    is_misfacing = is_misfacing || report.misfacing_edges > 0 || report.is_inside_out;
    has_duplicates = has_duplicates || report.duplicate_faces > 0;
    has_crossings = has_crossings || (report.crossings && !report.crossings->lines.empty());
  }

  QStringList Words() const {
    QStringList words;
    if (holes == 1) {
      words.append(ObjectListModel::tr("Not closed: 1 hole"));
    } else if (holes > 1) {
      words.append(ObjectListModel::tr("Not closed: %L1 holes").arg(holes));
    }
    if (crowded_edges > 0) {
      words.append(ObjectListModel::tr("Edges with more than two faces"));
    }
    if (is_misfacing) {
      words.append(ObjectListModel::tr("Faces that face the wrong way"));
    }
    if (has_duplicates) {
      words.append(ObjectListModel::tr("Duplicate faces"));
    }
    if (has_crossings) {
      words.append(ObjectListModel::tr("Surfaces that cross each other"));
    }
    return words;
  }
};

}  // namespace

ObjectListModel::ObjectListModel(QObject* parent) : QAbstractListModel(parent) {
  connect(&pictures_, &ObjectPictures::drawn, this, [this] {
    if (!rows_.empty()) {
      emit dataChanged(index(0), index(count() - 1), {kPicture});
    }
  });
  connect(&ViewColors::Instance(), &ViewColors::changed, this, [this] {
    if (document_) {
      pictures_.Update(*document_->scene());
    }
  });
}

void ObjectListModel::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &ObjectListModel::Rebuild);
    connect(document_, &DocumentModel::meshesChecked, this, &ObjectListModel::Rebuild);
    connect(document_, &DocumentModel::platesChecked, this, [this] {
      if (!rows_.empty()) {
        emit dataChanged(index(0), index(count() - 1), {kDetail});
      }
    });
    connect(document_, &DocumentModel::isolationChanged, this, &ObjectListModel::Rebuild);
    connect(document_, &DocumentModel::originChanged, this, &ObjectListModel::Rebuild);
    connect(document_, &DocumentModel::selectionChanged, this, [this] {
      if (!rows_.empty()) {
        emit dataChanged(index(0), index(count() - 1), {kSelected});
      }
    });
  }
  Rebuild();
  emit documentChanged();
}

int ObjectListModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : count();
}

QVariant ObjectListModel::data(const QModelIndex& index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
    return {};
  }
  const Row& row = rows_[static_cast<std::size_t>(index.row())];
  switch (role) {
    case Qt::DisplayRole:
    case kName:
      return row.name;
    case kDepth:
      return row.depth;
    case kDetail:
      if (row.plate) {
        const QList<double> usage = document_ ? document_->plateUsage() : QList<double>();
        return std::cmp_less(*row.plate, usage.size())
                   ? tr("Used: %1 %").arg(std::lround(usage[static_cast<int>(*row.plate)] * 100))
                   : QString();
      }
      return row.detail;
    case kIsFaulty:
      return row.needs_repair || row.is_outside;
    case kIsPlate:
      return row.plate.has_value();
    case kSelected:
      return IsSelected(row);
    case kOwnName:
      return row.own_name;
    case kIsObject:
      return row.instance && !row.part;
    case kIsShown:
      return row.is_shown;
    case kIsLocked:
      return row.is_locked;
    case kNeedsRepair:
      return row.needs_repair;
    case kIsOutside:
      return row.is_outside;
    case kPlateNumber:
      return row.plate ? static_cast<int>(*row.plate) + 1 : 0;
    case kPicture:
      return row.instance ? pictures_.Of(*row.instance, row.part) : QImage();
    default:
      return {};
  }
}

bool ObjectListModel::IsSelected(const Row& row) const {
  if (!row.instance || !document_ || !document_->selection().contains(*row.instance)) {
    return false;
  }
  const std::optional<std::size_t>& part = document_->selected_part();
  return !part || row.part == part;
}

const ObjectListModel::Row* ObjectListModel::RowAt(int row) const {
  return row >= 0 && row < count() ? &rows_[static_cast<std::size_t>(row)] : nullptr;
}

void ObjectListModel::rename(int row, const QString& name) {
  const Row* const found = RowAt(row);
  if (found != nullptr && found->instance && document_) {
    const InstanceId id = *found->instance;
    document_->Rename(id.object, found->part, name);
  } else if (found != nullptr && found->plate && document_) {
    document_->RenamePlate(*found->plate, name);
  }
}

void ObjectListModel::removePlate(int row) {
  const Row* const found = RowAt(row);
  if (found != nullptr && found->plate && document_) {
    document_->removePlate(static_cast<int>(*found->plate));
  }
}

void ObjectListModel::setShown(int row, bool is_shown) {
  const Row* const found = RowAt(row);
  if (found != nullptr && found->instance && document_) {
    document_->SetHidden({*found->instance}, !is_shown);
  }
}

void ObjectListModel::setLocked(int row, bool is_locked) {
  const Row* const found = RowAt(row);
  if (found != nullptr && found->instance && document_) {
    document_->SetLocked({*found->instance}, is_locked);
  }
}

void ObjectListModel::moveTo(int row, int target) {
  const Row* const from = RowAt(row);
  const Row* const to = RowAt(target);
  if (from != nullptr && to != nullptr && from->instance && to->instance && document_) {
    document_->MoveInList(from->instance->object, to->instance->object);
  }
}

int ObjectListModel::firstSelected() const {
  for (int i = 0; i < count(); ++i) {
    if (data(index(i), kSelected).toBool()) {
      return i;
    }
  }
  return -1;
}

QHash<int, QByteArray> ObjectListModel::roleNames() const {
  return {{kName, "name"},
          {kDepth, "depth"},
          {kDetail, "detail"},
          {kIsFaulty, "isFaulty"},
          {kIsPlate, "isPlate"},
          {kSelected, "selected"},
          {kOwnName, "ownName"},
          {kIsObject, "isObject"},
          {kIsShown, "isShown"},
          {kIsLocked, "isLocked"},
          {kNeedsRepair, "needsRepair"},
          {kIsOutside, "isOutside"},
          {kPlateNumber, "plateNumber"},
          {kPicture, "picture"}};
}

void ObjectListModel::activate(int row, const QString& action) {
  if (row < 0 || row >= count() || !document_) {
    return;
  }
  const std::optional<InstanceId> instance = rows_[static_cast<std::size_t>(row)].instance;
  const std::optional<std::size_t> part = rows_[static_cast<std::size_t>(row)].part;
  const std::string id = action.toStdString();
  const std::optional<std::size_t> plate = rows_[static_cast<std::size_t>(row)].plate;
  if (plate && id == action::kSelect) {
    document_->SelectPlate(*plate);
  } else if (instance && id == action::kToggleSelected) {
    document_->ToggleSelected(*instance);
  } else if (instance && id == action::kSelect) {
    if (part) {
      document_->SelectPart(*instance, *part);
    } else {
      document_->SetSelection({*instance});
    }
  }
}

void ObjectListModel::Rebuild() {
  std::vector<Row> old = std::exchange(rows_, {});
  if (document_) {
    const Scene& scene = *document_->scene();
    hidden_ = document_->Hidden(scene);
    pictures_.Update(scene);
    for (std::size_t plate = 0; plate < scene.plates.size(); ++plate) {
      if (scene.plates.size() > 1) {
        const QString number = tr("Plate %1").arg(plate + 1);
        const QString name = QString::fromStdString(scene.plates[plate].name);
        Row row;
        row.name = name.isEmpty() ? number : tr("%1: %2").arg(number, name);
        row.own_name = name;
        row.plate = plate;
        rows_.push_back(std::move(row));
      }
      for (const Object& object : scene.objects) {
        for (std::size_t i = 0; i < object.instances.size(); ++i) {
          if (object.instances[i].plate == plate) {
            AddObject(object, i);
          }
        }
      }
    }
  }
  std::swap(rows_, old);
  // Keeping the rows that stay keeps the place in the list, and what has the keyboard.
  const int old_count = static_cast<int>(rows_.size());
  const int new_count = static_cast<int>(old.size());
  if (new_count > old_count) {
    beginInsertRows({}, old_count, new_count - 1);
    rows_ = std::move(old);
    endInsertRows();
  } else if (new_count < old_count) {
    beginRemoveRows({}, new_count, old_count - 1);
    rows_ = std::move(old);
    endRemoveRows();
  } else {
    rows_ = std::move(old);
  }
  if (!rows_.empty()) {
    emit dataChanged(index(0), index(count() - 1));
  }
}

void ObjectListModel::AddObject(const Object& object, std::size_t index) {
  const int depth = document_->scene()->plates.size() > 1 ? 1 : 0;
  const MeshReports& reports = *document_->reports();
  const InstanceId id{object.id, index};
  Row row;
  row.name = QString::fromStdString(object.name);
  row.depth = depth;
  row.instance = id;
  row.own_name = row.name;
  row.is_shown = !hidden_.contains(id);
  row.is_locked = object.instances[index].is_locked;
  if (row.name.isEmpty()) {
    row.name = tr("Unnamed");
  }
  if (index > 0) {
    //: A copy of an object. %1 is its name, and %2 its number.
    row.name = tr("%1 (%2)").arg(row.name).arg(index + 1);
  }
  Faults all;
  std::vector<Row> parts;
  for (const Part& part : object.parts) {
    Faults faults;
    if (const auto report = reports.find(part.mesh); report != reports.end()) {
      faults.Add(*report->second);
      all.Add(*report->second);
    }
    QStringList words = faults.Words();
    const bool needs_repair = !words.isEmpty();
    if (part.role != PartRole::kNormal) {
      words.prepend(RoleName(part.role));
    }
    const QString name = QString::fromStdString(part.name);
    parts.push_back({.name = name.isEmpty() ? tr("Unnamed") : name,
                     .depth = depth + 1,
                     .detail = words.join(QStringLiteral(" · ")),
                     .needs_repair = needs_repair,
                     .instance = id,
                     .part = parts.size(),
                     .own_name = name,
                     .is_shown = row.is_shown,
                     .is_locked = row.is_locked});
  }
  QStringList words = all.Words();
  row.needs_repair = !words.isEmpty();
  // Design has no plates.
  const PlateFault fault = DocumentModel::IsDesign()
                               ? PlateFault::kNone
                               : FaultOf(*document_->scene(), object, object.instances[index]);
  row.is_outside = fault != PlateFault::kNone;
  switch (fault) {
    case PlateFault::kNone:
      break;
    case PlateFault::kOutside:
      words.append(tr("Outside the plate"));
      break;
    case PlateFault::kBlockedArea:
      words.append(tr("Where the printer can't print"));
      break;
    case PlateFault::kBelow:
      words.append(tr("Below the plate"));
      break;
    case PlateFault::kTooHigh:
      words.append(tr("Too high for the printer"));
      break;
  }
  row.detail = words.join(QStringLiteral(" · "));
  rows_.push_back(std::move(row));
  if (parts.size() > 1) {
    std::ranges::move(parts, std::back_inserter(rows_));
  }
}

}  // namespace mulciber
