#ifndef MULCIBER_UI_FAULT_LIST_MODEL_H_
#define MULCIBER_UI_FAULT_LIST_MODEL_H_

#include <QAbstractListModel>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <optional>
#include <vector>

#include "document_model.h"

namespace mulciber {

// What is wrong with the selected objects, with one row for each hole.
class FaultListModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(int count READ count NOTIFY countChanged)

 public:
  enum Role {
    kText = Qt::UserRole,
    kHasPlace,  // True if the view can be moved to it.
    kIsHole,    // True if it can be filled by itself.
  };

  explicit FaultListModel(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  int count() const { return static_cast<int>(rows_.size()); }
  int rowCount(const QModelIndex& parent) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  struct Hole {
    ObjectId object{};
    MeshPtr mesh;
    std::vector<Vec3f> outline;
  };
  // Nothing if the row isn't about one hole.
  std::optional<Hole> HoleOf(int row) const;

  // Where the fault of a row is in the world, or nothing.
  std::optional<Bounds> PlaceOf(int row) const;

 signals:
  void documentChanged();
  void countChanged();

 private:
  struct Row {
    QString text;
    std::optional<Bounds> place;
    ObjectId object{};
    MeshPtr mesh;          // Null if it isn't about one hole.
    std::size_t hole = 0;  // In the report of the mesh.
  };

  void Rebuild();
  void AddPart(ObjectId object, const Part& part, const Matrix4& world, const MeshReport& report);

  QPointer<DocumentModel> document_;
  std::vector<Row> rows_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_FAULT_LIST_MODEL_H_
