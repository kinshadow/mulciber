#ifndef MULCIBER_UI_WORK_PLANE_TOOL_H_
#define MULCIBER_UI_WORK_PLANE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <optional>

#include "core/document/work_plane.h"
#include "core/geometry/mesh_features.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Chooses the work plane of a document: on a flat face that was clicked, or at any height and angle
// (DT11). The plane stays when the tool is closed.
class WorkPlaneTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  // Whether a click chooses a face.
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  Q_PROPERTY(bool hasPlane READ hasPlane NOTIFY changed)
  // In millimeters and degrees, from the face or the ground. See WorkPlane.
  Q_PROPERTY(double height READ height WRITE setHeight NOTIFY changed)
  Q_PROPERTY(double turn READ turn WRITE setTurn NOTIFY changed)
  Q_PROPERTY(double leanX READ leanX WRITE setLeanX NOTIFY changed)
  Q_PROPERTY(double leanY READ leanY WRITE setLeanY NOTIFY changed)
  // Why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)

 public:
  explicit WorkPlaneTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  bool hasPlane() const { return document_ && document_->hasWorkPlane(); }
  double height() const { return plane_.height_mm; }
  void setHeight(double millimeters) { SetNumber(plane_.height_mm, millimeters); }
  double turn() const { return plane_.turn_degrees; }
  void setTurn(double degrees) { SetAngle(plane_.turn_degrees, degrees); }
  double leanX() const { return plane_.lean_x_degrees; }
  void setLeanX(double degrees) { SetAngle(plane_.lean_x_degrees, degrees); }
  double leanY() const { return plane_.lean_y_degrees; }
  void setLeanY(double degrees) { SetAngle(plane_.lean_y_degrees, degrees); }
  QString problem() const { return problem_; }

  // Puts the plane flat on the ground or in the middle of the first plate, to change its height and
  // angle from there.
  Q_INVOKABLE void startOnGround();
  // Works without a plane again.
  Q_INVOKABLE void leavePlane();
  // Closes the tool. The plane stays.
  void back() { setActive(false); }

  // What is under the pointer.
  void Hover(const std::optional<PickHit>& hit);
  void Click(const PickHit& hit);
  // The face, to show in the view.
  const std::optional<Feature>& hovered() const { return hovered_; }

 signals:
  void documentChanged();
  void changed();

 private:
  void Use(const Matrix4& start);
  void SetNumber(double& number, double value);
  void SetAngle(double& number, double degrees);
  void UseWaitingClick();

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  FeatureCache features_;
  std::optional<PickHit> hovered_hit_;
  std::optional<PickHit> waiting_click_;  // Until the features are ready.
  std::optional<Feature> hovered_;
  WorkPlane plane_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_WORK_PLANE_TOOL_H_
