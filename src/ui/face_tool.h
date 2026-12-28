#ifndef MULCIBER_UI_FACE_TOOL_H_
#define MULCIBER_UI_FACE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <memory>
#include <optional>
#include <variant>

#include "core/document/face_move.h"
#include "core/geometry/mesh_features.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Moves a flat face of an object in or out (DT9): click it, then drag its arrow or type how far.
// Shows the result before it is applied. The face is forgotten when the document changes.
class FaceTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  Q_PROPERTY(bool hasFace READ hasFace NOTIFY changed)
  // In millimeters. Negative numbers push the face in.
  Q_PROPERTY(double distance READ distance WRITE setDistance NOTIFY changed)
  // The result for the newest distance isn't there yet.
  Q_PROPERTY(bool isWorking READ isWorking NOTIFY changed)
  // Why it can't be done, or why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

 public:
  explicit FaceTool(QObject* parent = nullptr);
  ~FaceTool() override;

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  bool hasFace() const { return face_.has_value(); }
  double distance() const { return distance_; }
  void setDistance(double millimeters);
  bool isWorking() const { return running_ != nullptr; }
  QString problem() const { return problem_; }
  bool canApply() const { return preview_ != nullptr && !isWorking() && problem_.isEmpty(); }

  // Changes the document, as one undo step. After that, the next face can be clicked.
  Q_INVOKABLE void apply();
  // Forgets the face, or ends if there is none.
  Q_INVOKABLE void back();

  // What is under the pointer.
  void Hover(const std::optional<PickHit>& hit);
  void Click(const PickHit& hit);

  // To show in the view.
  const std::optional<Feature>& hovered() const { return hovered_; }
  // The face that was clicked, where it was.
  const std::optional<Feature>& face() const { return face_; }
  // At the middle of the moved face, with z outward. Only if there is a face.
  Matrix4 HandleFrame() const;
  // The document with the face moved, or null if nothing has changed.
  const ScenePtr& preview() const { return preview_; }

 signals:
  void documentChanged();
  void changed();

 private:
  using Result = std::shared_ptr<const std::variant<Scene, MoveFaceError>>;

  void Forget();
  std::optional<Feature> FeatureAt(const PickHit& hit);
  void UseWaitingClick();
  void Use(const PickHit& hit, const Feature& feature);
  void StopWork();
  void Update();
  void StartWork();
  void Receive(const std::shared_ptr<SolidProgress>& work, const Result& result);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  FeatureCache features_;
  std::optional<PickHit> hovered_hit_;
  std::optional<PickHit> waiting_click_;  // Until the features are ready.
  std::optional<Feature> hovered_;
  std::optional<Feature> face_;
  FaceMoveRequest request_;
  double distance_ = 0;
  std::shared_ptr<SolidProgress> running_;  // Null if nothing is.
  bool is_outdated_ = false;                // The distance has changed since that began.
  ScenePtr preview_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_FACE_TOOL_H_
