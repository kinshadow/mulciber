#ifndef MULCIBER_UI_OBJECT_LIST_MODEL_H_
#define MULCIBER_UI_OBJECT_LIST_MODEL_H_

#include <QAbstractListModel>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <cstddef>
#include <optional>
#include <vector>

#include "document_model.h"
#include "object_pictures.h"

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
    kDepth,     // 0 for plates.
    kDetail,    // What is unusual, in words. Often empty.
    kIsFaulty,  // True if something needs attention.
    kIsPlate,
    kSelected,
    kOwnName,   // As it can be changed. Without the number of a copy, and maybe empty.
    kIsObject,  // False for plates and parts.
    kIsShown,   // Not while other objects are isolated either.
    kIsLocked,
    kNeedsRepair,
    kIsOutside,    // Of its plate, or where the printer can't print.
    kPlateNumber,  // From 1, or 0 if the row isn't about a plate.
    kPicture,      // A QImage. Null for plates, and until it is drawn.
  };

  explicit ObjectListModel(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  int count() const { return static_cast<int>(rows_.size()); }
  int rowCount(const QModelIndex& parent) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  // Selects the object, the part or everything on the plate of a row as `action` says, which is an
  // ID such as Controls::clickAction() gives.
  Q_INVOKABLE void activate(int row, const QString& action);

  // Each is one undo step, unless nothing changes. Rows that don't fit are ignored.
  Q_INVOKABLE void rename(int row, const QString& name);
  // The plate of a row, with everything on it.
  Q_INVOKABLE void removePlate(int row);
  Q_INVOKABLE void setShown(int row, bool is_shown);
  Q_INVOKABLE void setLocked(int row, bool is_locked);
  // Moves the object of a row to where that of `target` is.
  Q_INVOKABLE void moveTo(int row, int target);
  // The row of the first selected object, or -1.
  Q_INVOKABLE int firstSelected() const;

 signals:
  void documentChanged();

 private:
  struct Row {
    QString name;
    int depth = 0;
    QString detail;
    bool needs_repair = false;
    bool is_outside = false;
    std::optional<std::size_t> plate = {};  // Its number from 0, if the row is about one.
    std::optional<InstanceId> instance;
    std::optional<std::size_t> part;  // Its number, if the row is about one.
    QString own_name;
    bool is_shown = true;
    bool is_locked = false;
  };
  const Row* RowAt(int row) const;
  bool IsSelected(const Row& row) const;

  void Rebuild();
  void AddObject(const Object& object, std::size_t index);

  QPointer<DocumentModel> document_;
  std::vector<Row> rows_;
  ObjectPictures pictures_;
  Selection hidden_;  // While rows_ is being made.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_OBJECT_LIST_MODEL_H_
