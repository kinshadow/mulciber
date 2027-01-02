#ifndef MULCIBER_UI_THREAD_TOOL_H_
#define MULCIBER_UI_THREAD_TOOL_H_

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <cstddef>
#include <optional>

#include "core/document/screw_place.h"
#include "core/document/thread_place.h"
#include "core/geometry/mesh_features.h"
#include "core/geometry/screw_thread.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// Makes screw threads at a clicked place (DT18): a hole or a rod on a flat face, or in the wall of
// a hole or a pin that is there. Shows it before it is added. It becomes a part of the object. The
// place is forgotten when the document changes, but the size stays for the next one.
class ThreadTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // A screw, instead of a hole for one. A click on a hole or a pin sets this.
  Q_PROPERTY(bool isOutside READ isOutside WRITE setOutside NOTIFY changed)
  Q_PROPERTY(QStringList sizes READ sizes CONSTANT)
  // Setting one brings its usual numbers back. Empty if other numbers were typed.
  Q_PROPERTY(QString size READ size WRITE setSize NOTIFY changed)
  // In millimeters, as in ScrewThread, so without the allowance.
  Q_PROPERTY(double width READ width WRITE setWidth NOTIFY changed)
  Q_PROPERTY(double pitch READ pitch WRITE setPitch NOTIFY changed)
  // The same as for screw holes. Remembered in the settings.
  Q_PROPERTY(double allowance READ allowance WRITE setAllowance NOTIFY changed)
  Q_PROPERTY(bool isLeftHanded READ isLeftHanded WRITE setLeftHanded NOTIFY changed)
  // A number from End. Not for a rod on a face, which always has a length.
  Q_PROPERTY(int end READ end WRITE setEnd NOTIFY changed)
  Q_PROPERTY(bool hasEnd READ hasEnd NOTIFY changed)
  // From the face or the end of the wall.
  Q_PROPERTY(double length READ length WRITE setLength NOTIFY changed)
  // In the middle of a flat face, instead of where the click was.
  Q_PROPERTY(bool isInMiddle READ isInMiddle WRITE setInMiddle NOTIFY changed)
  // From there. On an upright face, to the right and up.
  Q_PROPERTY(double shiftX READ shiftX WRITE setShiftX NOTIFY changed)
  Q_PROPERTY(double shiftY READ shiftY WRITE setShiftY NOTIFY changed)
  Q_PROPERTY(bool hasPlace READ hasPlace NOTIFY changed)
  // It is in the wall of a hole or a pin.
  Q_PROPERTY(bool isOnWall READ isOnWall NOTIFY changed)
  // How large it will be, with the allowance.
  Q_PROPERTY(QString summary READ summary NOTIFY changed)
  // Why it can't be made, or why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

 public:
  // Where the thread ends. The numbers are used in QML. On a wall, the first two mean all of it.
  enum class End { kBehindWall, kBehindObject, kAtLength };

  explicit ThreadTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  bool isOutside() const { return is_outside_; }
  void setOutside(bool outside);
  QStringList sizes() const;
  QString size() const;
  void setSize(const QString& name);
  double width() const { return thread_.width; }
  void setWidth(double millimeters);
  double pitch() const { return thread_.pitch; }
  void setPitch(double millimeters);
  double allowance() const { return thread_.allowance; }
  void setAllowance(double millimeters);
  bool isLeftHanded() const { return thread_.is_left_handed; }
  void setLeftHanded(bool value);
  int end() const { return static_cast<int>(end_); }
  void setEnd(int end);
  bool hasEnd() const { return !is_outside_ || isOnWall(); }
  double length() const { return length_; }
  void setLength(double millimeters);
  bool isInMiddle() const { return is_in_middle_; }
  void setInMiddle(bool value);
  double shiftX() const { return shift_x_; }
  void setShiftX(double millimeters);
  double shiftY() const { return shift_y_; }
  void setShiftY(double millimeters);
  bool hasPlace() const { return place_.has_value(); }
  bool isOnWall() const { return place_ && place_->wall; }
  QString summary() const;
  QString problem() const { return problem_; }
  bool canApply() const { return preview_ != nullptr; }

  // Changes the document, as one undo step. After that, the next can be placed.
  Q_INVOKABLE void apply();
  // Forgets the place, or ends if there is none.
  Q_INVOKABLE void back();

  // What is under the pointer. Round edges within `reach_mm` count too: the thread goes into their
  // middle. Another click moves the thread there.
  void Hover(const std::optional<PickHit>& hit, double reach_mm);
  void Click(const PickHit& hit, double reach_mm);

  // To show in the view.
  const std::optional<Feature>& hovered() const { return hovered_; }
  // The document with the thread, or null if there is nothing to show.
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
    std::optional<RoundWall> wall;
    double area = 0;  // Of the face, in square millimeters.
  };

  void SettingsChanged();
  void Forget();
  // What a click there would mean. Nothing if the mesh wasn't looked at yet.
  std::optional<Feature> FeatureAt(const PickedPlace& place);
  void UseWaitingClick();
  void Use(const PickHit& hit, const Feature& feature);
  void UseSize(std::size_t index);
  void UpdatePreview();
  // Where the thread goes, and the numbers for it. Nothing if there is a problem.
  std::optional<ScrewPlace> FitToFace(const Place& clicked);
  std::optional<ScrewPlace> FitToWall(const RoundWall& wall);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  FeatureCache features_;
  std::optional<PickedPlace> hovered_place_;
  std::optional<PickedPlace> waiting_click_;  // Until the features are ready.
  std::optional<Feature> hovered_;
  ScrewThread thread_;  // Its kind and ends are only right after UpdatePreview().
  bool is_outside_ = false;
  End end_ = End::kBehindWall;
  double length_ = 10;
  bool is_in_middle_ = false;
  double shift_x_ = 0;
  double shift_y_ = 0;
  std::optional<Place> place_;
  ScenePtr preview_;
  QString problem_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_THREAD_TOOL_H_
