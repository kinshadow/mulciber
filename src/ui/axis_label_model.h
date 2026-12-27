#ifndef MULCIBER_UI_AXIS_LABEL_MODEL_H_
#define MULCIBER_UI_AXIS_LABEL_MODEL_H_

#include <QAbstractListModel>
#include <QString>
#include <QtQmlIntegration>
#include <vector>

namespace mulciber {

// What is written along the axes of the ground, and where in the viewport. Rows are used again
// while the view moves, so that their items don't have to be made for each picture.
class AxisLabelModel : public QAbstractListModel {
  Q_OBJECT
  QML_ANONYMOUS

 public:
  enum Role { kText = Qt::UserRole, kSpotX, kSpotY, kAxis };

  struct Row {
    QString text;
    double x = 0;
    double y = 0;
    int axis = 0;  // A number from mulciber::Axis, or -1 for the origin.

    friend bool operator==(const Row&, const Row&) = default;
  };

  using QAbstractListModel::QAbstractListModel;

  void Show(std::vector<Row> rows);

  int rowCount(const QModelIndex& parent) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

 private:
  std::vector<Row> rows_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_AXIS_LABEL_MODEL_H_
