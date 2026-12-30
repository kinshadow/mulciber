#include "mesh_shell_model.h"

#include <QLocale>
#include <algorithm>
#include <numeric>
#include <optional>

#include "core/input/input_map.h"
#include "user_settings.h"

namespace mulciber {

MeshShellModel::MeshShellModel(QObject* parent) : QAbstractListModel(parent) {
  connect(&UserSettings::Instance(), &UserSettings::unitsChanged, this, &MeshShellModel::Rebuild);
}

void MeshShellModel::setTool(MeshEditTool* tool) {
  if (tool == tool_) {
    return;
  }
  if (tool_) {
    disconnect(tool_, nullptr, this, nullptr);
  }
  tool_ = tool;
  if (tool_) {
    connect(tool_, &MeshEditTool::shellsChanged, this, &MeshShellModel::Rebuild);
    connect(tool_, &MeshEditTool::changed, this, &MeshShellModel::SelectionChanged);
    const auto listen = [this] {
      if (document_) {
        disconnect(document_, nullptr, this, nullptr);
      }
      document_ = tool_->document();
      if (document_) {
        connect(document_, &DocumentModel::meshesChecked, this, &MeshShellModel::faultsChanged);
      }
    };
    connect(tool_, &MeshEditTool::documentChanged, this, listen);
    listen();
  }
  Rebuild();
  emit toolChanged();
}

void MeshShellModel::Rebuild() {
  beginResetModel();
  facts_ = tool_ ? tool_->shells() : nullptr;
  order_.resize(facts_ ? facts_->size() : 0);
  std::iota(order_.begin(), order_.end(), 0U);
  std::ranges::stable_sort(order_, std::ranges::greater(),
                           [this](std::uint32_t shell) { return (*facts_)[shell].LongestSide(); });
  endResetModel();
  emit countChanged();
  emit faultsChanged();
  emit selectionChanged();
}

void MeshShellModel::SelectionChanged() {
  if (!order_.empty()) {
    emit dataChanged(index(0), index(count() - 1), {kIsSelected});
  }
  emit selectionChanged();
}

int MeshShellModel::firstSelected() const {
  const auto found = std::ranges::find_if(
      order_, [this](std::uint32_t shell) { return tool_ && tool_->IsShellSelected(shell); });
  return found == order_.end() ? -1 : static_cast<int>(found - order_.begin());
}

int MeshShellModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> MeshShellModel::roleNames() const {
  return {{kName, "name"},       {kSize, "size"},         {kDetail, "detail"},
          {kCount, "triangles"}, {kIsFaulty, "isFaulty"}, {kIsSelected, "isSelected"}};
}

QVariant MeshShellModel::data(const QModelIndex& index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid) || !facts_) {
    return {};
  }
  const std::uint32_t shell = order_[static_cast<std::size_t>(index.row())];
  const ShellFacts& facts = (*facts_)[shell];
  const UserSettings& user = UserSettings::Instance();
  const QLocale locale;
  switch (role) {
    case Qt::DisplayRole:
    case kName:
      return tr("Shell %L1").arg(index.row() + 1);
    case kSize: {
      const Vec3d size = facts.bounds.size();
      const auto length = [&](double millimeters) {
        return locale.toString(millimeters / user.unitMillimeters(), 'g', 4);
      };
      const QString sides =
          tr("%1 × %2 × %3 %4")
              .arg(length(size.x), length(size.y), length(size.z), user.unitName());
      return facts.volume_mm3 > 0 ? tr("%1 · %2").arg(sides, user.VolumeText(facts.volume_mm3))
                                  : sides;
    }
    case kDetail: {
      QStringList lines;
      if (facts.place == ShellFacts::Place::kCavity) {
        lines += tr("Cavity");
      } else if (facts.place == ShellFacts::Place::kInside) {
        lines += tr("Inside another shell");
      }
      if (facts.holes > 0) {
        lines += facts.holes == 1 ? tr("1 hole") : tr("%L1 holes").arg(facts.holes);
      }
      if (facts.crowded_edges > 0) {
        lines += tr("Edges with more than two faces: %L1").arg(facts.crowded_edges);
      }
      if (facts.misfacing_edges > 0) {
        lines += tr("Edges between faces that face opposite ways: %L1").arg(facts.misfacing_edges);
      }
      if (facts.duplicate_faces > 0) {
        lines += tr("Duplicate faces: %L1").arg(facts.duplicate_faces);
      }
      if (facts.is_inside_out) {
        lines += tr("All faces face inward");
      }
      return lines.join(QStringLiteral(" · "));
    }
    case kCount:
      return facts.triangle_count == 1 ? tr("1 triangle")
                                       : tr("%L1 triangles").arg(facts.triangle_count);
    case kIsFaulty:
      return facts.is_faulty();
    case kIsSelected:
      return tool_ && tool_->IsShellSelected(shell);
    default:
      return {};
  }
}

std::shared_ptr<const MeshReport> MeshShellModel::Report() const {
  if (!tool_ || !document_ || !tool_->mesh()) {
    return nullptr;
  }
  const auto found = document_->reports()->find(tool_->mesh());
  return found != document_->reports()->end() ? found->second : nullptr;
}

bool MeshShellModel::isChecked() const { return Report() != nullptr; }

QStringList MeshShellModel::faults() const {
  const auto report = Report();
  if (!report) {
    return {};
  }
  QStringList result;
  const auto add = [&result](const QString& text, std::size_t count) {
    if (count > 0) {
      result += text.arg(count);
    }
  };
  add(tr("Holes: %L1"), report->holes.size());
  add(tr("Edges with more than two faces: %L1"), report->crowded_edges.size());
  add(tr("Edges between faces that face opposite ways: %L1"), report->misfacing_edges);
  add(tr("Duplicate faces: %L1"), report->duplicate_faces);
  if (report->is_inside_out) {
    result += tr("All faces face inward");
  }
  if (const std::optional<Crossings>& crossings = report->crossings) {
    add(crossings->has_more ? tr("Pairs of faces that cross each other: more than %L1")
                            : tr("Pairs of faces that cross each other: %L1"),
        crossings->lines.size());
  }
  return result;
}

void MeshShellModel::activate(int row, const QString& action) {
  if (tool_ && row >= 0 && row < count()) {
    tool_->ClickShell(order_[static_cast<std::size_t>(row)],
                      action.toStdString() == action::kToggleSelected);
  }
}

void MeshShellModel::hover(int row) {
  if (tool_) {
    tool_->HoverShell(row >= 0 && row < count()
                          ? std::optional(order_[static_cast<std::size_t>(row)])
                          : std::nullopt);
  }
}

}  // namespace mulciber
