#ifndef MULCIBER_UI_MESH_EDIT_TOOL_H_
#define MULCIBER_UI_MESH_EDIT_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <array>
#include <memory>
#include <optional>
#include <string_view>
#include <variant>
#include <vector>

#include "core/document/mesh_edit.h"
#include "core/geometry/mesh_elements.h"
#include "core/geometry/mesh_features.h"
#include "core/view/element_box.h"
#include "core/view/pick.h"
#include "document_model.h"

namespace mulciber {

// The mode for editing the mesh of one part (AE1). Knows what is selected in it, and changes it.
// Meanwhile nothing is selected in the document. The mode ends as soon as something is.
class MeshEditTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  // Starts with the selected part, or lets the user click one.
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // The part is known, and nothing has to be asked before it can be changed.
  Q_PROPERTY(bool isEditing READ isEditing NOTIFY changed)
  // The mesh isn't known yet, or is being changed.
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)
  // Of the part, together with that of its object.
  Q_PROPERTY(QString name READ name NOTIFY changed)
  // What must be said before entering: how many copies would change, and whether the part has sizes
  // or text that can't be changed afterwards.
  Q_PROPERTY(int copyCount READ copyCount NOTIFY changed)
  Q_PROPERTY(bool losesSettings READ losesSettings NOTIFY changed)

  // What is selected, a number from Kind.
  Q_PROPERTY(int kind READ kind WRITE setKind NOTIFY changed)
  // How much a click takes, a number from Reach. Not every kind has all of them.
  Q_PROPERTY(int reach READ reach WRITE setReach NOTIFY changed)
  // For Smooth: how much the surface may bend from one triangle to the next, in degrees.
  Q_PROPERTY(double angle READ angle WRITE setAngle NOTIFY changed)
  // A click or a box leaves the rest selected.
  Q_PROPERTY(bool isAdding READ isAdding WRITE setAdding NOTIFY changed)
  // A box also takes what is hidden behind the surface.
  Q_PROPERTY(bool takesHidden READ takesHidden WRITE setTakesHidden NOTIFY changed)
  Q_PROPERTY(int count READ count NOTIFY changed)
  // What is selected, in words. Empty if that is nothing.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)
  // Why nothing was done. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)

 public:
  // QML needs a capital at the start. The order is that of ElementKind.
  enum class Kind { Vertices, Edges, Triangles, Shells };  // NOLINT(readability-identifier-naming)
  Q_ENUM(Kind)
  enum class Reach { One, Flat, Smooth, Loop };  // NOLINT(readability-identifier-naming)
  Q_ENUM(Reach)

  explicit MeshEditTool(QObject* parent = nullptr);
  ~MeshEditTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return state_ != State::kOff; }
  void setActive(bool active);
  bool isEditing() const { return state_ == State::kEditing; }
  bool isWorking() const { return isEditing() && (!known_ || running_ || is_checking_); }
  QString name() const;
  int copyCount() const;
  bool losesSettings() const;
  int kind() const { return static_cast<int>(kind_); }
  void setKind(int kind);
  int reach() const;
  void setReach(int reach);
  double angle() const { return angle_; }
  void setAngle(double degrees);
  bool isAdding() const { return is_adding_; }
  void setAdding(bool is_adding);
  bool takesHidden() const { return takes_hidden_; }
  void setTakesHidden(bool takes_hidden);
  int count() const { return static_cast<int>(selection_.count()); }
  QString summary() const;
  QString problem() const { return problem_; }

  // The answer to asked(). If the copy is to be changed `alone`, it becomes an object of its own.
  // For no answer, there is setActive(false).
  Q_INVOKABLE void enter(bool alone);
  // Ends if the part is a solid, or wasn't changed. Otherwise comes brokenFound().
  Q_INVOKABLE void leave();
  // Ends, whatever the part is, and selects it.
  Q_INVOKABLE void leaveAsItIs();
  // One step: stops working, or unselects all, or leaves.
  Q_INVOKABLE void back();

  Q_INVOKABLE void selectAll();
  Q_INVOKABLE void unselectAll();
  Q_INVOKABLE void invert();
  Q_INVOKABLE void grow();
  Q_INVOKABLE void shrink();
  Q_INVOKABLE void selectConnected();
  Q_INVOKABLE void deleteSelected();

  void Hover(const std::optional<PickHit>& hit);
  // With `toggles`, the rest stays, and what was selected already is taken away.
  void Click(const std::optional<PickHit>& hit, bool toggles);
  void SelectInside(const Camera& camera, double aspect_ratio, const ViewBox& box,
                    const std::optional<Cut>& cut);

  // What can be clicked now.
  ScenePtr clickable_scene() const;
  // Only while the mode is on, and not while a part is still to be clicked.
  const EditedPart& place() const { return place_; }
  // For the view, in the world. Null if there is nothing of it.
  const std::shared_ptr<const std::vector<Facet>>& facets() const { return facets_; }
  const std::shared_ptr<const std::vector<std::array<Vec3d, 2>>>& lines() const { return lines_; }
  const std::shared_ptr<const std::vector<Vec3d>>& points() const { return points_; }
  // What a click would take. Shells and other large areas have only their border, if any.
  const ElementLook& hovered_look() const { return hovered_look_; }
  // Of what is selected, or else of the part.
  std::optional<Bounds> BoundsToShow() const;

 signals:
  void documentChanged();
  void changed();
  // The user must choose how to enter. See copyCount and losesSettings.
  void asked();
  // The part isn't a solid, so the user must choose how to leave.
  void brokenFound();

 private:
  enum class State { kOff, kChoosing, kAsking, kEditing };
  // What is found out about a mesh, in the background.
  struct Known {
    explicit Known(const MeshPtr& mesh) : elements(mesh), features(mesh) {}
    MeshElements elements;
    MeshFeatures features;
  };
  using Result = std::variant<std::shared_ptr<const ChangedObjects>, ObjectChangeError>;

  bool has_place() const {
    return document_ && (state_ == State::kAsking || state_ == State::kEditing);
  }
  void Choose(const EditedPart& place);
  void DocumentChanged();
  // Looks at the mesh, if it is another one than before.
  void Learn();
  void End();
  // What the click takes. Empty if it is still unknown.
  ElementSet At(const PickHit& hit) const;
  void Use(ElementSet selection);
  void UpdateLook();
  void ForgetHovered();
  // Changes the mesh in the background, as one undo step.
  void Run(std::string_view operation, const QString& step);
  void Receive(const std::shared_ptr<SolidProgress>& work, const ScenePtr& before,
               const QString& step, const Result& result);

  QPointer<DocumentModel> document_;
  State state_ = State::kOff;
  EditedPart place_;    // Counts only if has_place().
  MeshPtr first_mesh_;  // When the mode was entered.
  MeshPtr mesh_;        // The one that `known_` is about, or will be.
  std::shared_ptr<const Known> known_;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  bool is_checking_ = false;
  QString problem_;

  ElementKind kind_ = ElementKind::kTriangle;
  Reach triangle_reach_ = Reach::One;
  Reach edge_reach_ = Reach::One;
  double angle_ = 30;
  bool is_adding_ = false;
  bool takes_hidden_ = false;
  ElementSet selection_;
  std::shared_ptr<const std::vector<Facet>> facets_;
  std::shared_ptr<const std::vector<std::array<Vec3d, 2>>> lines_;
  std::shared_ptr<const std::vector<Vec3d>> points_;
  ElementSet hovered_;
  ElementLook hovered_look_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_MESH_EDIT_TOOL_H_
