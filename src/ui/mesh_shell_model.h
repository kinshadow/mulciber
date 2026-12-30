#ifndef MULCIBER_UI_MESH_SHELL_MODEL_H_
#define MULCIBER_UI_MESH_SHELL_MODEL_H_

#include <QAbstractListModel>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <cstdint>
#include <memory>
#include <vector>

#include "core/geometry/shell_facts.h"
#include "mesh_edit_tool.h"

namespace mulciber {

// The shells of the mesh that is being edited, the largest first (AE4), and what is wrong with it.
class MeshShellModel : public QAbstractListModel {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::MeshEditTool* tool READ tool WRITE setTool NOTIFY toolChanged REQUIRED)
  Q_PROPERTY(int count READ count NOTIFY countChanged)
  // False while the mesh is looked at.
  Q_PROPERTY(bool isKnown READ isKnown NOTIFY countChanged)
  // A line for each kind of fault in the whole mesh, with how many there are.
  Q_PROPERTY(QStringList faults READ faults NOTIFY faultsChanged)
  Q_PROPERTY(bool isChecked READ isChecked NOTIFY faultsChanged)
  // The first selected row, or -1.
  Q_PROPERTY(int firstSelected READ firstSelected NOTIFY selectionChanged)

 public:
  enum Role {
    kName = Qt::UserRole,
    kSize,    // Width, depth and height, and the volume if it encloses any.
    kDetail,  // What is special or wrong, often empty.
    kCount,   // Of triangles, in words.
    kIsFaulty,
    kIsSelected,
  };

  explicit MeshShellModel(QObject* parent = nullptr);

  MeshEditTool* tool() const { return tool_; }
  void setTool(MeshEditTool* tool);

  int count() const { return static_cast<int>(order_.size()); }
  bool isKnown() const { return facts_ != nullptr; }
  QStringList faults() const;
  bool isChecked() const;
  int firstSelected() const;
  int rowCount(const QModelIndex& parent) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  // Does to the shell what a click with this action would do in the view.
  Q_INVOKABLE void activate(int row, const QString& action);
  // Shows in the view where it is, or nothing for -1.
  Q_INVOKABLE void hover(int row);

 signals:
  void toolChanged();
  void countChanged();
  void faultsChanged();
  void selectionChanged();

 private:
  void Rebuild();
  void SelectionChanged();
  std::shared_ptr<const MeshReport> Report() const;

  QPointer<MeshEditTool> tool_;
  QPointer<DocumentModel> document_;  // Whose checks we listen to.
  std::shared_ptr<const std::vector<ShellFacts>> facts_;
  std::vector<std::uint32_t> order_;  // The number of the shell in each row.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_MESH_SHELL_MODEL_H_
