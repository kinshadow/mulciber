#ifndef MULCIBER_UI_MESH_FAULT_MODEL_H_
#define MULCIBER_UI_MESH_FAULT_MODEL_H_

#include <QAbstractListModel>
#include <QPointer>
#include <QQmlEngine>
#include <QStringList>
#include <memory>
#include <vector>

#include "core/geometry/mesh_faults.h"
#include "document_model.h"
#include "mesh_edit_tool.h"

namespace mulciber {

// What is wrong with the mesh that is being edited: a row for each kind of fault. Steps through the
// places one at a time, and selects them (AR1).
class MeshFaultModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::MeshEditTool* tool READ tool WRITE setTool NOTIFY toolChanged REQUIRED)
  // Of kinds.
  Q_PROPERTY(int count READ count NOTIFY changed)
  // False while the mesh is looked at.
  Q_PROPERTY(bool isChecked READ isChecked NOTIFY changed)
  // The row of the place that was chosen last, or -1.
  Q_PROPERTY(int currentRow READ currentRow NOTIFY changed)
  // Which one that is, such as "Hole 2 of 3". Empty if there is none.
  Q_PROPERTY(QString currentText READ currentText NOTIFY changed)
  // That kind, or the first one if none was chosen, has more than one place.
  Q_PROPERTY(bool canChooseAll READ canChooseAll NOTIFY changed)
  // Actions that repair this kind of fault, or the first one if none was chosen.
  Q_PROPERTY(QStringList repairs READ repairs NOTIFY changed)

 public:
  enum Role {
    kText = Qt::UserRole,  // The kind, and how many there are.
    kIsCurrent,
  };

  explicit MeshFaultModel(QObject* parent = nullptr);

  MeshEditTool* tool() const { return tool_; }
  void setTool(MeshEditTool* tool);

  int count() const { return static_cast<int>(rows_.size()); }
  bool isChecked() const { return places_ != nullptr; }
  int currentRow() const;
  QString currentText() const;
  bool canChooseAll() const;
  QStringList repairs() const;
  int rowCount(const QModelIndex& parent) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  // Selects the first place of this kind, or the next one if one was chosen already.
  Q_INVOKABLE void choose(int row);
  // Selects all places of the kind that was chosen last, or of the first one.
  Q_INVOKABLE void chooseAll();
  // Goes on by so many places, and from the last one to the first.
  Q_INVOKABLE void step(int count);

 signals:
  void toolChanged();
  void changed();
  // A place was selected. `facing` is from where it is seen best, in the world, or zero.
  void chosen(const mulciber::Vec3d& facing);

 private:
  using Places = std::vector<FaultPlace>;
  struct Row {
    FaultKind kind = FaultKind::kHole;
    std::size_t first = 0;  // In the list of places.
    std::size_t place_count = 0;
    std::size_t element_count = 0;
  };

  void Learn();
  void Use(std::shared_ptr<const Places> places);
  void Select(std::size_t place);
  // After selecting: shows that, and moves the camera.
  void Show(std::size_t place, bool is_all, const Vec3d& facing);

  QPointer<MeshEditTool> tool_;
  QPointer<DocumentModel> document_;  // Whose checks we listen to.
  // What the places are about, or will be.
  MeshPtr mesh_;
  std::shared_ptr<const MeshReport> report_;
  std::shared_ptr<const std::vector<ShellFacts>> shells_;
  std::shared_ptr<const Places> places_;  // Null while they are unknown.
  std::vector<Row> rows_;
  int current_ = -1;     // In the list of places.
  bool is_all_ = false;  // All places of this kind are selected, and `current_` is the first.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_MESH_FAULT_MODEL_H_
