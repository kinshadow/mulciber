#ifndef MULCIBER_UI_EDGE_TOOL_H_
#define MULCIBER_UI_EDGE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/edge_rounding.h"
#include "core/geometry/sharp_edges.h"
#include "core/view/pick.h"
#include "document_model.h"

namespace mulciber {

// Rounds or bevels edges of an object by an exact size (DT13). A click on an edge chooses it, with
// all that go on from it without a corner. A click on a face chooses all around it. Another click
// lets go of them. Shows the result before it is applied. The shape and size stay for the next
// edges.
class EdgeTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  Q_PROPERTY(bool isBevel READ isBevel WRITE setBevel NOTIFY changed)
  // The radius, or the width that a bevel takes from each face, in millimeters.
  Q_PROPERTY(double size READ size WRITE setSize NOTIFY changed)
  Q_PROPERTY(bool hasEdges READ hasEdges NOTIFY changed)
  // There is an object to choose all edges of.
  Q_PROPERTY(bool canChooseAll READ canChooseAll NOTIFY changed)
  // The result for the newest settings isn't there yet.
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)
  // How much is chosen. Empty if nothing is.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)
  // Why it can't be done, or why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

 public:
  using Lines = std::vector<std::array<Vec3d, 2>>;

  explicit EdgeTool(QObject* parent = nullptr);
  ~EdgeTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  bool isBevel() const { return shape_.is_bevel; }
  void setBevel(bool bevel);
  double size() const { return shape_.size_mm; }
  void setSize(double millimeters);
  bool hasEdges() const { return !chosen_.empty(); }
  bool canChooseAll() const;
  bool isWorking() const { return running_ != nullptr; }
  QString summary() const;
  QString problem() const { return problem_; }
  bool canApply() const { return preview_ != nullptr && !isWorking(); }

  // All of the part that edges were chosen of, or of the selected object.
  Q_INVOKABLE void chooseAll();
  // Changes the document, as one undo step. After that, other edges can be clicked.
  Q_INVOKABLE void apply();
  // Forgets the edges, or ends if there are none.
  Q_INVOKABLE void back();

  // What is under the pointer. Edges count if they are within `reach_mm`.
  void Hover(const std::optional<PickHit>& hit, double reach_mm);
  void Click(const PickHit& hit, double reach_mm);

  // To show in the view, where they are in the document now.
  const Lines& hovered() const { return hovered_lines_; }
  const Lines& chosen() const { return chosen_lines_; }
  // Those that don't work with this size.
  const Lines& faulty() const { return faulty_lines_; }
  // The document with the edges rounded, or null if there is nothing to show.
  const ScenePtr& preview() const { return preview_; }

 signals:
  void documentChanged();
  void changed();

 private:
  struct Place {
    InstanceId copy;
    std::size_t part = 0;
    std::size_t triangle = 0;
    Vec3d point = {};
    double reach_mm = 0;
    bool is_all = false;  // Of the part. Then the last three mean nothing.
  };
  // Null while they are looked for. Nothing in it if the mesh isn't solid.
  using Edges = std::shared_ptr<const std::optional<SharpEdges>>;
  struct Known {
    Matrix4 to_world;
    Edges edges;
  };
  using Result = std::shared_ptr<const std::variant<Scene, RoundEdgesError>>;

  // Starts to look for them if they aren't known.
  Edges EdgesOf(const Place& place);
  std::vector<std::uint32_t> EdgesAt(const SharpEdges& edges, const Place& place) const;
  // Nothing if the part is gone.
  std::optional<Matrix4> WorldOf(const Place& place) const;
  Lines LinesOf(const SharpEdges& edges, const std::vector<std::uint32_t>& numbers,
                const Place& place) const;
  std::optional<Place> PlaceForAll() const;
  void UpdateHovered();
  void UseWaiting();
  void Use(const Place& place, const SharpEdges& edges);
  void Forget();
  void StopWork();
  void Start();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  EdgeShape shape_;
  std::map<MeshPtr, Known> known_;
  std::optional<Place> hovered_;
  std::optional<Place> waiting_;       // A click, until the edges are known.
  std::optional<Place> place_;         // Of the part with the chosen edges.
  std::vector<std::uint32_t> chosen_;  // Sorted.
  double length_mm_ = 0;
  Lines hovered_lines_;
  Lines chosen_lines_;
  Lines faulty_lines_;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  ScenePtr preview_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_EDGE_TOOL_H_
