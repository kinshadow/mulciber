#include "mesh_fault_model.h"

#include <QLocale>
#include <algorithm>
#include <utility>

#include "background.h"
#include "core/input/input_map.h"

namespace mulciber {

MeshFaultModel::MeshFaultModel(QObject* parent) : QAbstractListModel(parent) {}

void MeshFaultModel::setTool(MeshEditTool* tool) {
  if (tool == tool_) {
    return;
  }
  if (tool_) {
    disconnect(tool_, nullptr, this, nullptr);
  }
  tool_ = tool;
  if (tool_) {
    connect(tool_, &MeshEditTool::shellsChanged, this, &MeshFaultModel::Learn);
    const auto listen = [this] {
      if (document_) {
        disconnect(document_, nullptr, this, nullptr);
      }
      document_ = tool_->document();
      if (document_) {
        connect(document_, &DocumentModel::meshesChecked, this, &MeshFaultModel::Learn);
      }
    };
    connect(tool_, &MeshEditTool::documentChanged, this, listen);
    listen();
  }
  Learn();
  emit toolChanged();
}

void MeshFaultModel::Learn() {
  const std::shared_ptr<const MeshElements> elements = tool_ ? tool_->SharedElements() : nullptr;
  const auto shells = tool_ ? tool_->shells() : nullptr;
  std::shared_ptr<const MeshReport> report;
  if (elements && shells && document_) {
    const auto found = document_->reports()->find(elements->mesh());
    report = found != document_->reports()->end() ? found->second : nullptr;
  }
  if (!report) {
    mesh_.reset();
    report_.reset();
    shells_.reset();
    Use(nullptr);
    return;
  }
  if (elements->mesh() == mesh_ && report == report_ && shells == shells_) {
    return;
  }
  if (elements->mesh() != mesh_) {
    Use(nullptr);
  }
  mesh_ = elements->mesh();
  report_ = report;
  shells_ = shells;
  RunInBackground<std::shared_ptr<const Places>>(
      this,
      [elements, report, shells] {
        return std::make_shared<const Places>(FindFaults(*elements, *report, *shells));
      },
      [this, report, shells](const std::shared_ptr<const Places>& places) {
        if (report == report_ && shells == shells_) {
          Use(places);
        }
      });
}

void MeshFaultModel::Use(std::shared_ptr<const Places> places) {
  if (!places && !places_) {
    return;
  }
  beginResetModel();
  // The search for crossings comes later, and only adds to the end.
  const auto current = static_cast<std::size_t>(std::max(current_, 0));
  if (!places || !places_ || current_ < 0 || current >= places->size() ||
      (*places)[current].elements != (*places_)[current].elements) {
    current_ = -1;
    is_all_ = false;
  }
  places_ = std::move(places);
  rows_.clear();
  for (std::size_t i = 0; places_ && i < places_->size(); ++i) {
    const FaultPlace& place = (*places_)[i];
    if (rows_.empty() || rows_.back().kind != place.kind) {
      rows_.push_back({.kind = place.kind, .first = i});
    }
    ++rows_.back().place_count;
    rows_.back().element_count += place.elements.size();
  }
  endResetModel();
  emit changed();
}

int MeshFaultModel::currentRow() const {
  const auto found = std::ranges::find_if(rows_, [this](const Row& row) {
    return current_ >= static_cast<int>(row.first) &&
           current_ < static_cast<int>(row.first + row.place_count);
  });
  return found == rows_.end() ? -1 : static_cast<int>(found - rows_.begin());
}

QString MeshFaultModel::currentText() const {
  const int row_number = currentRow();
  if (row_number < 0) {
    return {};
  }
  const Row& row = rows_[static_cast<std::size_t>(row_number)];
  if (is_all_) {
    //: All faults of one kind are selected, and this is in how many places they are.
    return tr("All %L1").arg(row.place_count);
  }
  QString text;
  switch (row.kind) {
    case FaultKind::kHole:
      //: One of the faults of a mesh, such as "Hole 2 of 3".
      text = tr("Hole %L1 of %L2");
      break;
    case FaultKind::kInsideOut:
      text = tr("Shell %L1 of %L2");
      break;
    default:
      text = tr("Place %L1 of %L2");
      break;
  }
  return text.arg(static_cast<std::size_t>(current_) - row.first + 1).arg(row.place_count);
}

QStringList MeshFaultModel::repairs() const {
  if (rows_.empty()) {
    return {};
  }
  const auto of = [](auto... actions) {
    return QStringList{
        QString::fromUtf8(actions.data(), static_cast<qsizetype>(actions.size()))...};
  };
  switch (rows_[static_cast<std::size_t>(std::max(currentRow(), 0))].kind) {
    case FaultKind::kHole:
      return of(action::kMeshFillHoles, action::kMeshStitch, action::kMeshThicken);
    case FaultKind::kCrowdedEdge:
      return of(action::kMeshSplitShared);
    case FaultKind::kFlipped:
    case FaultKind::kInsideOut:
      return of(action::kMeshTurnFaces);
    case FaultKind::kDuplicate:
    case FaultKind::kFlat:
      return of(action::kMeshRemoveFaulty);
    case FaultKind::kCrossing:
      return of(action::kMeshResolve, action::kMeshWrap);
  }
  return {};
}

int MeshFaultModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> MeshFaultModel::roleNames() const {
  return {{kText, "description"}, {kIsCurrent, "isCurrent"}};
}

QVariant MeshFaultModel::data(const QModelIndex& index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
    return {};
  }
  const Row& row = rows_[static_cast<std::size_t>(index.row())];
  if (role == kIsCurrent) {
    return index.row() == currentRow();
  }
  if (role != kText && role != Qt::DisplayRole) {
    return {};
  }
  QString kind;
  switch (row.kind) {
    case FaultKind::kHole:
      return tr("Holes: %L1").arg(row.place_count);
    case FaultKind::kInsideOut:
      return tr("Shells that are inside out: %L1").arg(row.place_count);
    case FaultKind::kCrowdedEdge:
      kind = tr("Edges with more than two faces: %1");
      break;
    case FaultKind::kFlipped:
      kind = tr("Faces that face the wrong way: %1");
      break;
    case FaultKind::kDuplicate:
      kind = tr("Duplicate faces: %1");
      break;
    case FaultKind::kFlat:
      kind = tr("Faces without area: %1");
      break;
    case FaultKind::kCrossing:
      kind = tr("Faces that cross each other: %1");
      break;
  }
  const QLocale locale;
  QString number = locale.toString(static_cast<qulonglong>(row.element_count));
  if (row.kind == FaultKind::kCrossing && report_) {
    if (const auto& crossings = report_->crossings; crossings && crossings->has_more) {
      number = tr("more than %1").arg(number);
    }
  }
  if (row.place_count > 1) {
    //: So many faults of a mesh, and in how many places they are.
    number = tr("%1, in %L2 places").arg(number).arg(row.place_count);
  }
  return kind.arg(number);
}

void MeshFaultModel::choose(int row) {
  if (row < 0 || row >= count()) {
    return;
  }
  const Row& chosen_row = rows_[static_cast<std::size_t>(row)];
  std::size_t place = 0;
  if (row == currentRow() && !is_all_) {
    place = (static_cast<std::size_t>(current_) - chosen_row.first + 1) % chosen_row.place_count;
  }
  Select(chosen_row.first + place);
}

bool MeshFaultModel::canChooseAll() const {
  return !rows_.empty() &&
         rows_[static_cast<std::size_t>(std::max(currentRow(), 0))].place_count > 1;
}

void MeshFaultModel::chooseAll() {
  if (rows_.empty() || !tool_) {
    return;
  }
  const Row& row = rows_[static_cast<std::size_t>(std::max(currentRow(), 0))];
  if (row.place_count == 1) {
    Select(row.first);
    return;
  }
  std::vector<std::uint32_t> elements;
  elements.reserve(row.element_count);
  for (std::size_t i = row.first; i < row.first + row.place_count; ++i) {
    const std::vector<std::uint32_t>& more = (*places_)[i].elements;
    elements.insert(elements.end(), more.begin(), more.end());
  }
  if (tool_->SelectOnly((*places_)[row.first].element_kind, elements)) {
    // They look to all sides, so the camera doesn't turn.
    Show(row.first, true, {});
  }
}

void MeshFaultModel::step(int count) {
  if (!places_ || places_->empty()) {
    return;
  }
  const auto size = static_cast<int>(places_->size());
  // The first step backward goes to the last one.
  // From all of a kind, it goes to the first of them, or to the one before.
  const int from = current_ < 0 && count < 0 ? 0 : is_all_ && count > 0 ? current_ - 1 : current_;
  Select(static_cast<std::size_t>(((from + count) % size + size) % size));
}

void MeshFaultModel::Select(std::size_t place) {
  const FaultPlace& fault = (*places_)[place];
  if (!tool_ || !tool_->SelectOnly(fault.element_kind, fault.elements)) {
    return;
  }
  Show(place, false, fault.facing);
}

void MeshFaultModel::Show(std::size_t place, bool is_all, const Vec3d& facing) {
  current_ = static_cast<int>(place);
  is_all_ = is_all;
  emit dataChanged(index(0), index(count() - 1), {kIsCurrent});
  emit changed();
  emit chosen(WorldOf(*tool_->document()->scene(), tool_->place()).TransformVector(facing));
}

}  // namespace mulciber
