#ifndef MULCIBER_UI_FACE_SELECT_TOOL_H_
#define MULCIBER_UI_FACE_SELECT_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "color_tool.h"
#include "core/document/face_selection.h"
#include "core/geometry/mesh_features.h"
#include "core/view/pick.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Selects faces that are clicked (SE3), and colors them. They stay selected until the surface
// changes or the tool is turned off.
class FaceSelectTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // What a click selects, a number from Kind.
  Q_PROPERTY(int kind READ kind WRITE setKind NOTIFY changed)
  // For Smooth: how much the surface may bend from one triangle to the next, in degrees.
  Q_PROPERTY(double angle READ angle WRITE setAngle NOTIFY changed)
  // How many triangles are selected, and their area in words.
  Q_PROPERTY(int count READ count NOTIFY selectionChanged)
  Q_PROPERTY(QString area READ area NOTIFY selectionChanged)
  // Why coloring did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)

 public:
  // QML needs a capital at the start.
  enum class Kind { OneTriangle, Flat, Smooth };  // NOLINT(readability-identifier-naming)
  Q_ENUM(Kind)

  explicit FaceSelectTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  int kind() const { return static_cast<int>(kind_); }
  void setKind(int kind);
  double angle() const { return angle_; }
  void setAngle(double degrees);
  int count() const { return static_cast<int>(selection_.count()); }
  QString area() const;
  QString problem() const { return problem_; }

  Q_INVOKABLE void clear();
  // Unselects all if there is something, and otherwise turns the tool off.
  Q_INVOKABLE void back();
  // Gives the faces a color from the list of the other tool.
  Q_INVOKABLE void color(const mulciber::ColorTool* colors, int index);

  void Hover(const std::optional<PickHit>& hit);
  // Selects only what was clicked, or nothing. With `adds`, the rest stays, and what was selected
  // already is taken away.
  void Click(const std::optional<PickHit>& hit, bool adds);

  const FaceSelection& selection() const { return selection_; }
  // For the view. Null if nothing is selected.
  const std::shared_ptr<const std::vector<Facet>>& surface() const { return surface_; }
  // The lines around it. Null in the same case.
  const std::shared_ptr<const std::vector<std::array<Vec3d, 2>>>& border() const { return border_; }
  // What a click would select.
  const std::optional<SurfaceArea>& hovered_area() const { return hovered_area_; }

 signals:
  void documentChanged();
  void changed();
  void selectionChanged();

 private:
  struct WaitingClick {
    PickHit hit;
    bool adds = false;
  };

  std::optional<SurfaceArea> AreaAt(const PickHit& hit);
  void UpdateHovered();
  void UseWaitingClicks();
  void UpdateSurface();
  void ForgetHovered();

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  Kind kind_ = Kind::Flat;
  double angle_ = 30;
  QString problem_;
  FaceSelection selection_;
  std::shared_ptr<const std::vector<Facet>> surface_;
  std::shared_ptr<const std::vector<std::array<Vec3d, 2>>> border_;
  FeatureCache features_;
  std::vector<WaitingClick> waiting_clicks_;  // Until the features are ready.
  std::optional<PickHit> hovered_hit_;
  std::optional<SurfaceArea> hovered_area_;
  std::optional<PickHit> area_hit_;  // The place that `hovered_area_` was found from.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_FACE_SELECT_TOOL_H_
