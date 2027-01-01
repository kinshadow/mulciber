#ifndef MULCIBER_UI_MESH_EDIT_TOOL_H_
#define MULCIBER_UI_MESH_EDIT_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QtQmlIntegration>
#include <array>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/mesh_edit.h"
#include "core/document/mesh_extract.h"
#include "core/document/saved_selection.h"
#include "core/geometry/mesh_elements.h"
#include "core/geometry/mesh_features.h"
#include "core/geometry/shell_facts.h"
#include "core/view/element_box.h"
#include "core/view/element_brush.h"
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
  // What is taken together, a number from Reach. Not every kind has all of them.
  Q_PROPERTY(int reach READ reach WRITE setReach NOTIFY changed)
  // For Smooth: how much the surface may bend from one triangle to the next, in degrees.
  Q_PROPERTY(double angle READ angle WRITE setAngle NOTIFY changed)
  // How wide the brush is in the view, in points.
  Q_PROPERTY(double brushSize READ brushSize WRITE setBrushSize NOTIFY changed)
  // Selecting has steps of its own, which come before those of the document. They are forgotten
  // when the document changes.
  Q_PROPERTY(bool canUndoSelecting READ canUndoSelecting NOTIFY changed)
  Q_PROPERTY(bool canRedoSelecting READ canRedoSelecting NOTIFY changed)
  // A click or a box leaves the rest selected. The brush always does.
  Q_PROPERTY(bool isAdding READ isAdding WRITE setAdding NOTIFY changed)
  // A box or the brush also takes what is hidden behind the surface.
  Q_PROPERTY(bool takesHidden READ takesHidden WRITE setTakesHidden NOTIFY changed)
  // The drag that selects a box draws a free line instead.
  Q_PROPERTY(bool hasLasso READ hasLasso WRITE setLasso NOTIFY changed)
  Q_PROPERTY(int count READ count NOTIFY changed)
  // What is selected, in words. Empty if that is nothing.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)
  // Why nothing was done. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  // What was saved under a name, with `name`, `summary` and `isEmpty`, if nothing of it is left.
  // Forgotten at the end of the mode.
  Q_PROPERTY(QVariantList saved READ saved NOTIFY savedChanged)

  // How to extract what is selected. Kept until the window closes.
  Q_PROPERTY(bool extractsParts READ extractsParts WRITE setExtractsParts NOTIFY changed)
  Q_PROPERTY(bool keepsOriginal READ keepsOriginal WRITE setKeepsOriginal NOTIFY changed)
  Q_PROPERTY(bool dividesGroups READ dividesGroups WRITE setDividesGroups NOTIFY changed)
  Q_PROPERTY(bool closesCuts READ closesCuts WRITE setClosesCuts NOTIFY changed)
  // Of vertices and edges: also triangles that have only some of them.
  Q_PROPERTY(bool takesTouching READ takesTouching WRITE setTakesTouching NOTIFY changed)
  // How many triangles that would be, and whether it would leave none.
  Q_PROPERTY(int extractCount READ extractCount NOTIFY changed)
  Q_PROPERTY(bool extractsAll READ extractsAll NOTIFY changed)

 public:
  // QML needs a capital at the start. The order is that of ElementKind.
  enum class Kind { Vertices, Edges, Triangles, Shells };  // NOLINT(readability-identifier-naming)
  Q_ENUM(Kind)
  // NOLINTNEXTLINE(readability-identifier-naming)
  enum class Reach { One, Flat, Smooth, Loop, Brush };
  Q_ENUM(Reach)
  // Hidden ones are solid inside of another one, where they change nothing.
  // NOLINTNEXTLINE(readability-identifier-naming)
  enum class ShellKind { Small, Hidden, Cavities, InsideOut };
  Q_ENUM(ShellKind)

  // NOLINTNEXTLINE(readability-identifier-naming)
  enum class TriangleKind { AllSidesShorter, AnySideLonger };
  Q_ENUM(TriangleKind)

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
  // Uses the brush, or again what was used before.
  void ToggleBrush();
  double brushSize() const { return brush_size_; }
  void setBrushSize(double points);
  bool canUndoSelecting() const { return CanSelect() && !undo_steps_.empty(); }
  bool canRedoSelecting() const { return CanSelect() && !redo_steps_.empty(); }
  bool isAdding() const { return is_adding_; }
  void setAdding(bool is_adding);
  bool takesHidden() const { return takes_hidden_; }
  void setTakesHidden(bool takes_hidden);
  bool hasLasso() const { return has_lasso_; }
  void setLasso(bool has_lasso) { SetOption(has_lasso_, has_lasso); }
  int count() const { return static_cast<int>(selection_.count()); }
  QString summary() const;
  QString problem() const { return problem_; }
  QVariantList saved() const;

  // The answer to asked(). If the copy is to be changed `alone`, it becomes an object of its own.
  // For no answer, there is setActive(false).
  Q_INVOKABLE void enter(bool alone);
  // Ends if the part is a solid, or wasn't changed. Otherwise comes brokenFound().
  Q_INVOKABLE void leave();
  // Ends, whatever the part is, and selects it.
  Q_INVOKABLE void leaveAsItIs();
  // One step: stops working, or unselects all, or leaves.
  Q_INVOKABLE void back();

  Q_INVOKABLE void undoSelecting();
  Q_INVOKABLE void redoSelecting();
  Q_INVOKABLE void selectAll();
  Q_INVOKABLE void unselectAll();
  Q_INVOKABLE void invert();
  Q_INVOKABLE void grow();
  Q_INVOKABLE void shrink();
  Q_INVOKABLE void selectConnected();
  Q_INVOKABLE void deleteSelected();
  // Lets the user choose how, with extractAsked().
  Q_INVOKABLE void askToExtract();
  Q_INVOKABLE void extract();
  // Shells of a kind, a number from ShellKind. Small ones have a width, depth and height that are
  // all less than this.
  Q_INVOKABLE void selectShells(int kind, double millimeters);
  // Triangles by the length of their sides in the world. `kind` is a number from TriangleKind.
  Q_INVOKABLE void selectTriangles(int kind, double millimeters);

  // Lets the user enter a name, with saveAsked().
  Q_INVOKABLE void askToSave();
  // Something that fits what is selected, and isn't used yet.
  Q_INVOKABLE QString freeName() const;
  Q_INVOKABLE bool isNameUsed(const QString& name) const;
  // Replaces what has the same name.
  Q_INVOKABLE void saveSelection(const QString& name);
  // Selects it again, by its place in the list. `action` is as for the list of shells: with the one
  // that adds, the rest stays selected.
  Q_INVOKABLE void selectSaved(int row, const QString& action);
  Q_INVOKABLE void removeSaved(int row);

  // For the list of shells. `toggles` is as for Click().
  void ClickShell(std::uint32_t shell, bool toggles);
  // Selects these and nothing else. False if nothing can be selected now.
  bool SelectOnly(ElementKind kind, std::span<const std::uint32_t> elements);
  void HoverShell(std::optional<std::uint32_t> shell);
  bool IsShellSelected(std::uint32_t shell) const;
  // How many lines show what a click would take.
  Q_INVOKABLE int hoveredLineCount() const { return static_cast<int>(hovered_look_.lines.size()); }
  // By the number of the shell. Null while they are being looked at.
  const std::shared_ptr<const std::vector<ShellFacts>>& shells() const { return shells_; }
  // Null unless a mesh is edited.
  const MeshPtr& mesh() const { return mesh_; }
  // Null while the mesh is being looked at, or something is changing it.
  const MeshElements* elements() const { return known_ && !running_ ? &known_->elements : nullptr; }
  // The same for use on another thread, also while something is changing the mesh.
  std::shared_ptr<const MeshElements> SharedElements() const {
    return known_ ? std::shared_ptr<const MeshElements>(known_, &known_->elements) : nullptr;
  }
  const ElementSet& selection() const { return selection_; }
  // Another number whenever something else is selected, or the mesh is another.
  int selectionNumber() const { return selection_number_; }
  // Makes this the document, as one undo step. What it says about the selection stays selected.
  void Commit(const QString& step, const ChangedObjects& changed);
  static QString ProblemText(ObjectChangeError error);

  bool extractsParts() const { return extracts_parts_; }
  void setExtractsParts(bool value) { SetOption(extracts_parts_, value); }
  bool keepsOriginal() const { return extract_options_.keeps_original; }
  void setKeepsOriginal(bool value) { SetOption(extract_options_.keeps_original, value); }
  bool dividesGroups() const { return extract_options_.divides; }
  void setDividesGroups(bool value) { SetOption(extract_options_.divides, value); }
  bool closesCuts() const { return extract_options_.closes; }
  void setClosesCuts(bool value) { SetOption(extract_options_.closes, value); }
  bool takesTouching() const { return takes_touching_; }
  void setTakesTouching(bool value) { SetOption(takes_touching_, value); }
  int extractCount() const { return static_cast<int>(ToExtract().count()); }
  bool extractsAll() const;

  void Hover(const std::optional<PickHit>& hit);
  // With `toggles`, the rest stays, and what was selected already is taken away.
  void Click(const std::optional<PickHit>& hit, bool toggles);
  void SelectInside(const Camera& camera, double aspect_ratio, const ViewBox& box,
                    const std::optional<Cut>& cut);
  // The same with a free line, whose places are measured like the box.
  void SelectInside(const Camera& camera, double aspect_ratio, std::span<const ViewSpot> outline,
                    const std::optional<Cut>& cut);

  // The brush can be used now.
  bool CanBrush() const { return is_brushing_ && CanSelect(); }
  // Starts selecting with the brush, or unselecting if it `removes`. False if nothing is under it.
  // Afterwards, a sweep ends with FinishSweep() or CancelSweep(), or by another change.
  bool StartSweep(const Camera& camera, const ViewSize& size, const std::optional<Cut>& cut,
                  const ViewSpot& spot, bool removes);
  void SweepTo(const ViewSpot& spot);
  void FinishSweep();
  // Selects again what was selected before. False if there is no sweep.
  bool CancelSweep();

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
  void extractAsked();
  void saveAsked();
  void savedChanged();
  // shells() is another list, or null.
  void shellsChanged();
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
  using ExtractResult = std::variant<std::shared_ptr<const ExtractedParts>, ObjectChangeError>;

  // What a brush was made for.
  struct BrushPlace {
    std::shared_ptr<const Known> known;
    ElementKind kind = ElementKind::kTriangle;
    Matrix4 world;
    Camera camera;
    ViewSize size;
    bool is_through = false;
    std::optional<Cut> cut;

    friend bool operator==(const BrushPlace&, const BrushPlace&) = default;
  };
  struct Sweep {
    ElementSet before;
    ViewSpot last;
    bool removes = false;
  };

  // What is learned about a new mesh.
  struct Learned {
    std::shared_ptr<const Known> known;
    std::vector<SavedSelection> saved;
  };

  bool CanSelect() const { return isEditing() && known_ && !running_ && !is_checking_; }
  bool has_place() const {
    return document_ && (state_ == State::kAsking || state_ == State::kEditing);
  }
  void Choose(const EditedPart& place);
  void DocumentChanged();
  // Looks at the mesh, if it is another one than before.
  void Learn();
  // Looks at the shells, if the mesh or its size is another than before.
  void LearnShells();
  void SetOption(bool& option, bool value) {
    if (option != value) {
      option = value;
      emit changed();
    }
  }
  ElementSet ToExtract() const;
  void End();
  // What the click takes. Empty if it is still unknown.
  ElementSet At(const PickHit& hit) const;
  // Adds them to what is selected, if the user wants that, or else selects only them.
  void UseFound(ElementSet found);
  // Such as "3 triangles".
  static QString CountText(ElementKind kind, std::size_t count);
  // Selects this, as one step.
  void Use(ElementSet selection);
  // The same without a step.
  void Show(ElementSet selection);
  void ForgetSteps();
  void AddStep(std::vector<ElementSet>& steps, ElementSet selection);
  void TakeStep(std::vector<ElementSet>& from, std::vector<ElementSet>& to);
  void UpdateLook();
  void ForgetHovered();
  void Remember(const MeshPtr& mesh, MeshSelection selection);
  // Changes the mesh in the background, as one undo step.
  void Run(std::string_view operation, const QString& step);
  void Receive(const std::shared_ptr<SolidProgress>& work, const ScenePtr& before,
               const QString& step, const Result& result);
  void ReceiveExtracted(const std::shared_ptr<SolidProgress>& work, const ScenePtr& before,
                        const QString& step, const ExtractResult& result);

  QPointer<DocumentModel> document_;
  State state_ = State::kOff;
  EditedPart place_;    // Counts only if has_place().
  MeshPtr first_mesh_;  // When the mode was entered.
  MeshPtr mesh_;        // The one that `known_` is about, or will be.
  std::shared_ptr<const Known> known_;
  // Null if they aren't known yet. They are about `shells_mesh_`, in `shells_world_`, or will be.
  std::shared_ptr<const std::vector<ShellFacts>> shells_;
  MeshPtr shells_mesh_;
  Matrix4 shells_world_;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  bool is_checking_ = false;
  QString problem_;

  ElementKind kind_ = ElementKind::kTriangle;
  Reach triangle_reach_ = Reach::One;
  Reach edge_reach_ = Reach::One;
  bool is_brushing_ = false;
  double brush_size_ = 40;
  double angle_ = 30;
  bool is_adding_ = false;
  bool takes_hidden_ = false;
  bool has_lasso_ = false;
  bool extracts_parts_ = false;
  ExtractOptions extract_options_;
  bool takes_touching_ = false;
  ElementSet selection_;
  int selection_number_ = 0;
  // What was selected before, and what was taken back. The newest is last.
  std::vector<ElementSet> undo_steps_;
  std::vector<ElementSet> redo_steps_;
  ScenePtr steps_scene_;
  // Kept after a sweep, as the next one is often from the same side.
  std::shared_ptr<const ElementBrush> brush_;
  BrushPlace brush_place_;
  std::optional<Sweep> sweep_;
  // Showing much takes longer than the pointer needs to its next place.
  QTimer look_timer_;
  // What was selected in earlier meshes, so that undoing brings it back. The newest is last.
  std::vector<std::pair<std::weak_ptr<const Mesh>, MeshSelection>> remembered_;
  std::vector<SavedSelection> saved_;
  int next_saved_id_ = 0;
  // The mesh that `saved_` is about, which is an earlier one while a new one is looked at.
  std::shared_ptr<const Known> saved_known_;
  // Where the triangles of a mesh come from that a change has just made.
  std::weak_ptr<const Mesh> sources_mesh_;
  std::shared_ptr<const std::vector<TriangleSource>> sources_;
  std::shared_ptr<const std::vector<Facet>> facets_;
  std::shared_ptr<const std::vector<std::array<Vec3d, 2>>> lines_;
  std::shared_ptr<const std::vector<Vec3d>> points_;
  ElementSet hovered_;
  ElementLook hovered_look_;
  // The pointer is in the list of shells. The view may say later that it has left that.
  bool is_in_list_ = false;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_MESH_EDIT_TOOL_H_
