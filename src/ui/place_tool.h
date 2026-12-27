#ifndef MULCIBER_UI_PLACE_TOOL_H_
#define MULCIBER_UI_PLACE_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <optional>
#include <vector>

#include "core/document/place.h"
#include "core/geometry/mesh_features.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Places objects against each other: a click on a face of what should move, then one on the face
// that it should touch. Two holes, pins or rims are put in line. Shows the result before it is
// applied. What was clicked is forgotten when the document changes.
class PlaceTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // How many were clicked: 0, 1 or 2.
  Q_PROPERTY(int step READ step NOTIFY changed)
  // Whether the first is a hole, a pin or a rim, and not a face.
  Q_PROPERTY(bool isRound READ isRound NOTIFY changed)
  // What will move, or empty.
  Q_PROPERTY(QString movingName READ movingName NOTIFY changed)
  // Why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)
  // A number from PlaceOptions::LineUp.
  Q_PROPERTY(int lineUp READ lineUp WRITE setLineUp NOTIFY changed)
  // In millimeters and degrees, as in PlaceOptions.
  Q_PROPERTY(double gap READ gap WRITE setGap NOTIFY changed)
  Q_PROPERTY(double shiftX READ shiftX WRITE setShiftX NOTIFY changed)
  Q_PROPERTY(double shiftY READ shiftY WRITE setShiftY NOTIFY changed)
  Q_PROPERTY(double turn READ turn WRITE setTurn NOTIFY changed)
  Q_PROPERTY(bool isTurnedOver READ isTurnedOver WRITE setTurnedOver NOTIFY changed)
  Q_PROPERTY(bool linesUpHeights READ linesUpHeights WRITE setLinesUpHeights NOTIFY changed)

 public:
  explicit PlaceTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  int step() const { return target_ ? 2 : moving_ ? 1 : 0; }
  bool isRound() const { return moving_ && IsRoundThing(*moving_); }
  QString movingName() const;
  QString problem() const { return problem_; }
  bool canApply() const { return preview_ != nullptr; }
  int lineUp() const { return static_cast<int>(options_.line_up); }
  void setLineUp(int line_up);
  double gap() const { return options_.gap_mm; }
  void setGap(double millimeters) { SetNumber(options_.gap_mm, millimeters); }
  double shiftX() const { return options_.shift_x_mm; }
  void setShiftX(double millimeters) { SetNumber(options_.shift_x_mm, millimeters); }
  double shiftY() const { return options_.shift_y_mm; }
  void setShiftY(double millimeters) { SetNumber(options_.shift_y_mm, millimeters); }
  double turn() const { return options_.turn_degrees; }
  void setTurn(double degrees);
  bool isTurnedOver() const { return options_.is_turned_over; }
  void setTurnedOver(bool value);
  bool linesUpHeights() const { return options_.lines_up_heights; }
  void setLinesUpHeights(bool value);

  // Changes the document, as one undo step. After that, the next can be placed.
  Q_INVOKABLE void apply();
  // Forgets the last click, or ends if there is none.
  Q_INVOKABLE void back();

  // What is under the pointer.
  void Hover(const std::optional<PickHit>& hit);
  void Click(const PickHit& hit);

  // To show in the view.
  const std::optional<Feature>& hovered() const { return hovered_; }
  // Where it is now, so not in preview().
  const std::optional<Feature>& moving() const { return moving_; }
  const std::optional<Feature>& target() const { return target_; }
  // The document as it would be, or null if there is nothing to show.
  const ScenePtr& preview() const { return preview_; }

 signals:
  void documentChanged();
  void changed();

 private:
  void SetNumber(double& number, double value);
  void Forget();
  // Those that needn't wait any more, in the order of the clicks.
  void UseWaitingClicks();
  void Use(const PickHit& hit, const Feature& feature);
  void UpdatePreview();
  std::optional<Matrix4> Change() const;

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  FeatureCache features_;
  std::optional<PickHit> hovered_hit_;
  std::vector<PickHit> waiting_clicks_;  // Until the features are ready. The oldest is first.
  std::optional<Feature> hovered_;
  std::optional<Feature> moving_;
  std::optional<Feature> target_;
  PlaceOptions options_;
  ScenePtr preview_;
  QString problem_;
  bool is_selecting_ = false;  // So a change of the selection is our own.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_PLACE_TOOL_H_
