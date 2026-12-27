#include "axis_label_model.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

namespace mulciber {

void AxisLabelModel::Show(std::vector<Row> rows) {
  if (rows == rows_) {
    return;
  }
  const auto old_count = static_cast<int>(rows_.size());
  const auto new_count = static_cast<int>(rows.size());
  if (new_count < old_count) {
    beginRemoveRows({}, new_count, old_count - 1);
    rows_.resize(rows.size());
    endRemoveRows();
  } else if (new_count > old_count) {
    beginInsertRows({}, old_count, new_count - 1);
    rows_.insert(rows_.end(), rows.begin() + old_count, rows.end());
    endInsertRows();
  }
  rows_ = std::move(rows);
  if (const int kept = std::min(old_count, new_count); kept > 0) {
    emit dataChanged(index(0), index(kept - 1));
  }
}

int AxisLabelModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant AxisLabelModel::data(const QModelIndex& index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
    return {};
  }
  const Row& row = rows_[static_cast<std::size_t>(index.row())];
  switch (role) {
    case kText:
      return row.text;
    case kSpotX:
      return row.x;
    case kSpotY:
      return row.y;
    case kAxis:
      return row.axis;
    default:
      return {};
  }
}

QHash<int, QByteArray> AxisLabelModel::roleNames() const {
  return {{kText, "text"}, {kSpotX, "spotX"}, {kSpotY, "spotY"}, {kAxis, "axis"}};
}

}  // namespace mulciber
