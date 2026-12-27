#include "fault_list_model.h"

#include <QLocale>
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "core/geometry/mesh_check.h"
#include "user_settings.h"

namespace mulciber {
namespace {

Bounds BoundsOf(std::span<const Vec3f> points, const Matrix4& world) {
  const Vec3d first = world.TransformPoint(ToDouble(points.front()));
  Bounds result{first, first};
  for (const Vec3f& point : points) {
    const Vec3d p = world.TransformPoint(ToDouble(point));
    result = result.MergedWith({p, p});
  }
  return result;
}

Bounds BoundsOf(std::span<const std::array<Vec3f, 2>> lines, const Matrix4& world) {
  Bounds result = BoundsOf(lines.front(), world);
  for (const std::array<Vec3f, 2>& line : lines) {
    result = result.MergedWith(BoundsOf(line, world));
  }
  return result;
}

}  // namespace

FaultListModel::FaultListModel(QObject* parent) : QAbstractListModel(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &FaultListModel::Rebuild);
}

void FaultListModel::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::changed, this, &FaultListModel::Rebuild);
    connect(document_, &DocumentModel::meshesChecked, this, &FaultListModel::Rebuild);
    connect(document_, &DocumentModel::selectionChanged, this, &FaultListModel::Rebuild);
  }
  Rebuild();
  emit documentChanged();
}

int FaultListModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : count();
}

QVariant FaultListModel::data(const QModelIndex& index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
    return {};
  }
  const Row& row = rows_[static_cast<std::size_t>(index.row())];
  switch (role) {
    case Qt::DisplayRole:
    case kText:
      return row.text;
    case kHasPlace:
      return row.place.has_value();
    case kIsHole:
      return row.mesh != nullptr;
    default:
      return {};
  }
}

QHash<int, QByteArray> FaultListModel::roleNames() const {
  return {{kText, "description"}, {kHasPlace, "hasPlace"}, {kIsHole, "isHole"}};
}

std::optional<Bounds> FaultListModel::PlaceOf(int row) const {
  return row >= 0 && row < count() ? rows_[static_cast<std::size_t>(row)].place : std::nullopt;
}

std::optional<FaultListModel::Hole> FaultListModel::HoleOf(int row) const {
  if (row < 0 || row >= count() || !document_) {
    return std::nullopt;
  }
  const Row& chosen = rows_[static_cast<std::size_t>(row)];
  const auto report = document_->reports()->find(chosen.mesh);
  if (!chosen.mesh || report == document_->reports()->end()) {
    return std::nullopt;
  }
  return Hole{chosen.object, chosen.mesh, report->second->holes.at(chosen.hole).outline};
}

void FaultListModel::Rebuild() {
  beginResetModel();
  rows_.clear();
  if (document_ && !document_->selection().empty()) {
    const Scene& scene = *document_->scene();
    const MeshReports& reports = *document_->reports();
    for (const Object& object : scene.objects) {
      for (std::size_t i = 0; i < object.instances.size(); ++i) {
        if (!document_->selection().contains({object.id, i})) {
          continue;
        }
        const Matrix4 world = scene.WorldTransform(object.instances[i]);
        for (const Part& part : object.parts) {
          if (const auto report = reports.find(part.mesh); report != reports.end()) {
            AddPart(object.id, part, world * part.transform, *report->second);
          }
        }
      }
    }
  }
  endResetModel();
  emit countChanged();
}

void FaultListModel::AddPart(ObjectId object, const Part& part, const Matrix4& world,
                             const MeshReport& report) {
  constexpr std::size_t kMaxHoles = 1'000;
  const QLocale locale;
  const auto add = [this](const QString& text, std::optional<Bounds> place = std::nullopt) {
    rows_.push_back({.text = text, .place = place, .object = {}, .mesh = nullptr});
  };
  for (std::size_t i = 0; i < std::min(report.holes.size(), kMaxHoles); ++i) {
    const Bounds bounds = BoundsOf(report.holes[i].outline, world);
    const UserSettings& user = UserSettings::Instance();
    add(tr("Hole %L1: %2 %3 across")
            .arg(i + 1)
            .arg(locale.toString(Length(bounds.size()) / user.unitMillimeters(), 'g', 3),
                 user.unitName()),
        bounds);
    rows_.back().object = object;
    rows_.back().mesh = part.mesh;
    rows_.back().hole = i;
  }
  if (report.holes.size() > kMaxHoles) {
    add(tr("%L1 smaller holes").arg(report.holes.size() - kMaxHoles));
  }
  if (!report.crowded_edges.empty()) {
    add(tr("Edges with more than two faces: %L1").arg(report.crowded_edges.size()),
        BoundsOf(report.crowded_edges, world));
  }
  if (report.crossings && !report.crossings->lines.empty()) {
    const std::vector<std::array<Vec3f, 2>>& lines = report.crossings->lines;
    add((report.crossings->has_more ? tr("Pairs of faces that cross each other: more than %L1")
                                    : tr("Pairs of faces that cross each other: %L1"))
            .arg(lines.size()),
        BoundsOf(lines, world));
  }
  const Bounds whole = part.mesh->bounds().Transformed(world);
  if (report.misfacing_edges > 0) {
    add(tr("Edges between faces that face opposite ways: %L1").arg(report.misfacing_edges), whole);
  }
  if (report.is_inside_out) {
    add(tr("All faces face inward"), whole);
  }
  if (report.duplicate_faces > 0) {
    add(tr("Duplicate faces: %L1").arg(report.duplicate_faces), whole);
  }
  if (report.flat_faces > 0) {
    add(tr("Faces without area: %L1. They do no harm.").arg(report.flat_faces));
  }
}

}  // namespace mulciber
