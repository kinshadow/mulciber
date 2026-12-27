#ifndef MULCIBER_UI_SECTION_VIEW_H_
#define MULCIBER_UI_SECTION_VIEW_H_

#include <QObject>
#include <QPointer>
#include <QtQmlIntegration>
#include <array>
#include <optional>

#include "core/geometry/mesh.h"
#include "core/view/tilted_plane.h"
#include "document_model.h"

namespace mulciber {

// Shows what is inside objects, by leaving out what is on one side of a plane: the one that its
// arrow points to. Doesn't change the document. Ends when another one is opened, or when there is
// nothing to look into.
class SectionView : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  // How far the plane is from the corner of the building plate, in millimeters. Grows to the right,
  // to the back or upward, whichever side is left out.
  Q_PROPERTY(double position READ position WRITE setPosition NOTIFY changed)
  // Between these, it goes through something.
  Q_PROPERTY(double minimum READ minimum NOTIFY changed)
  Q_PROPERTY(double maximum READ maximum NOTIFY changed)
  // Where the arrow leans to, in degrees. It points up if both are 0.
  Q_PROPERTY(double leanBack READ leanBack WRITE setLeanBack NOTIFY changed)
  Q_PROPERTY(double leanRight READ leanRight WRITE setLeanRight NOTIFY changed)

 public:
  explicit SectionView(QObject* parent = nullptr) : QObject(parent) {}

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);

  bool isActive() const { return is_active_; }
  // Begins in the middle of what is selected, or of everything, and leaves out the front.
  void setActive(bool active);
  double position() const;
  void setPosition(double millimeters);
  double minimum() const { return Range()[0]; }
  double maximum() const { return Range()[1]; }
  double leanBack() const { return plane_.lean_back; }
  void setLeanBack(double degrees);
  double leanRight() const { return plane_.lean_right; }
  void setLeanRight(double degrees);

  // Leaves out what is in front, on the right, or on top.
  Q_INVOKABLE void openFront() { Turn({0, -1, 0}); }
  Q_INVOKABLE void openRight() { Turn({1, 0, 0}); }
  Q_INVOKABLE void openTop() { Turn({0, 0, 1}); }
  // Leaves out the other side instead.
  Q_INVOKABLE void turnAround();

  // Nothing unless it is active.
  std::optional<Cut> cut() const;
  Matrix4 plane_frame() const { return plane_.Frame(); }
  void SetPlaneFrame(const Matrix4& frame);
  std::array<Vec3d, 4> PlaneOutline() const { return plane_.OutlineAround(bounds_); }

 signals:
  void documentChanged();
  void changed();

 private:
  // The arrow, or the other way if that is more to the right, to the back or upward.
  Vec3d Forward() const;
  std::array<double, 2> Range() const;
  void Turn(const Vec3d& arrow);
  void DocumentChanged();

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  Bounds bounds_;  // Of all objects.
  Vec3d corner_;   // Where positions are measured from, in the world.
  TiltedPlane plane_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SECTION_VIEW_H_
