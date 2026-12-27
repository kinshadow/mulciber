#ifndef MULCIBER_UI_SCREW_TOOL_H_
#define MULCIBER_UI_SCREW_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <cstddef>
#include <optional>

#include "core/document/screw_place.h"
#include "core/geometry/mesh_features.h"
#include "core/geometry/screw_hole.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Makes holes for screws, inserts and nuts at a clicked place on a face (DT8). Shows the hole
// before it is added. It becomes a part of the object that takes material away. The place is
// forgotten when the document changes, but the kind and size stay for the next one.
class ScrewTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // A number from ScrewHoleKind.
  Q_PROPERTY(int kind READ kind WRITE setKind NOTIFY changed)
  // The names of those that there are for the kind. Setting one brings its usual numbers back.
  Q_PROPERTY(QStringList sizes READ sizes NOTIFY changed)
  Q_PROPERTY(QString size READ size WRITE setSize NOTIFY changed)
  // In millimeters, as in ScrewHole, so without the allowance.
  Q_PROPERTY(double holeWidth READ holeWidth WRITE setHoleWidth NOTIFY changed)
  Q_PROPERTY(bool hasHead READ hasHead NOTIFY changed)
  Q_PROPERTY(double headWidth READ headWidth WRITE setHeadWidth NOTIFY changed)
  Q_PROPERTY(double headDepth READ headDepth WRITE setHeadDepth NOTIFY changed)
  // Remembered in the settings.
  Q_PROPERTY(double allowance READ allowance WRITE setAllowance NOTIFY changed)
  // A number from End.
  Q_PROPERTY(int end READ end WRITE setEnd NOTIFY changed)
  Q_PROPERTY(double depth READ depth WRITE setDepth NOTIFY changed)
  // In the middle of a flat face, instead of where the click was.
  Q_PROPERTY(bool isInMiddle READ isInMiddle WRITE setInMiddle NOTIFY changed)
  // From there. On an upright face, to the right and up.
  Q_PROPERTY(double shiftX READ shiftX WRITE setShiftX NOTIFY changed)
  Q_PROPERTY(double shiftY READ shiftY WRITE setShiftY NOTIFY changed)
  Q_PROPERTY(bool hasPlace READ hasPlace NOTIFY changed)
  // How large it will be, with the allowance.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)
  // Why the last click did nothing, or what may be wrong with the hole. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

 public:
  // Where the hole ends. The numbers are used in QML.
  enum class End { kBehindWall, kBehindObject, kAtDepth };

  explicit ScrewTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  int kind() const { return static_cast<int>(hole_.kind); }
  void setKind(int kind);
  QStringList sizes() const;
  QString size() const;
  void setSize(const QString& name);
  double holeWidth() const { return hole_.width; }
  void setHoleWidth(double millimeters) { SetNumber(hole_.width, millimeters); }
  bool hasHead() const { return HasHead(hole_.kind); }
  double headWidth() const { return hole_.head_width; }
  void setHeadWidth(double millimeters) { SetNumber(hole_.head_width, millimeters); }
  double headDepth() const { return HeadDepth(hole_); }
  void setHeadDepth(double millimeters) { SetNumber(hole_.head_depth, millimeters); }
  double allowance() const { return hole_.allowance; }
  void setAllowance(double millimeters);
  int end() const { return static_cast<int>(end_); }
  void setEnd(int end);
  double depth() const { return depth_; }
  void setDepth(double millimeters);
  bool isInMiddle() const { return is_in_middle_; }
  void setInMiddle(bool value);
  double shiftX() const { return shift_x_; }
  void setShiftX(double millimeters) { SetNumber(shift_x_, millimeters); }
  double shiftY() const { return shift_y_; }
  void setShiftY(double millimeters) { SetNumber(shift_y_, millimeters); }
  bool hasPlace() const { return place_.has_value(); }
  QString summary() const;
  QString problem() const { return problem_; }
  bool canApply() const { return preview_ != nullptr; }

  // Changes the document, as one undo step. After that, the next can be placed.
  Q_INVOKABLE void apply();
  // Forgets the place, or ends if there is none.
  Q_INVOKABLE void back();

  // What is under the pointer. Round edges within `reach_mm` count too: the hole goes into their
  // middle. Another click moves the hole there.
  void Hover(const std::optional<PickHit>& hit, double reach_mm);
  void Click(const PickHit& hit, double reach_mm);

  // To show in the view.
  const std::optional<Feature>& hovered() const { return hovered_; }
  // The document with the hole, or null if there is nothing to show.
  const ScenePtr& preview() const { return preview_; }

 signals:
  void documentChanged();
  void changed();

 private:
  // A place that was clicked.
  struct Place {
    InstanceId copy;
    ScrewPlace clicked;
    std::optional<Vec3d> middle;  // Of the face, if it is flat.
  };

  void SetNumber(double& number, double value);
  void UseUsualNumbers();
  void SettingsChanged();
  void Forget();
  // What a click there would mean. Nothing if the mesh wasn't looked at yet.
  std::optional<Feature> FeatureAt(const PickedPlace& place);
  void UseWaitingClick();
  void Use(const PickHit& hit, const Feature& feature);
  void UpdatePreview();

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  FeatureCache features_;
  std::optional<PickedPlace> hovered_place_;
  std::optional<PickedPlace> waiting_click_;  // Until the features are ready.
  std::optional<Feature> hovered_;
  std::size_t size_ = 2;  // In ScrewSizes().
  ScrewHole hole_;        // Its depth is only right after UpdatePreview().
  End end_ = End::kBehindWall;
  double depth_ = 10;
  bool is_in_middle_ = false;
  double shift_x_ = 0;
  double shift_y_ = 0;
  std::optional<Place> place_;
  ScenePtr preview_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SCREW_TOOL_H_
