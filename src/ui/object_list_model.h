#ifndef MULCIBER_UI_OBJECT_LIST_MODEL_H_
#define MULCIBER_UI_OBJECT_LIST_MODEL_H_

#include <QAbstractListModel>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <optional>
#include <vector>

#include "document_model.h"

namespace mulciber {

// The plates, the copies of objects on them, and their parts, one below the other.
class ObjectListModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)

 public:
  enum Role {
    kName = Qt::UserRole,
    kDepth,       // 0 for plates.
    kDetail,      // What is unusual, in words. Often empty.
    kIsFaulty,    // True if something needs attention.
    kSelectable,  // False for plates.
    kSelected,
  };

  using QAbstractListModel::QAbstractListModel;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  int count() const { return static_cast<int>(rows_.size()); }
  int rowCount(const QModelIndex& parent) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  // Selects the object of a row as `action` says, which is an ID such as Controls::clickAction()
  // gives.
  Q_INVOKABLE void activate(int row, const QString& action);

 signals:
  void documentChanged();

 private:
  struct Row {
    QString name;
    int depth = 0;
    QString detail;
    bool is_faulty = false;
    std::optional<InstanceId> instance;
  };

  void Rebuild();
  void AddObject(const Object& object, std::size_t index);

  QPointer<DocumentModel> document_;
  std::vector<Row> rows_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_OBJECT_LIST_MODEL_H_
