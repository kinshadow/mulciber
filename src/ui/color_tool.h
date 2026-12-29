#ifndef MULCIBER_UI_COLOR_TOOL_H_
#define MULCIBER_UI_COLOR_TOOL_H_

#include <QColor>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQmlIntegration>
#include <optional>
#include <vector>

#include "core/document/coloring.h"
#include "core/geometry/mesh_features.h"
#include "core/view/pick.h"
#include "document_model.h"
#include "feature_cache.h"

namespace mulciber {

// One color to choose, for the user.
struct ColorItem {
  Q_GADGET
  QML_VALUE_TYPE(colorItem)
  Q_PROPERTY(QString name MEMBER name CONSTANT)
  Q_PROPERTY(QColor color MEMBER color CONSTANT)  // Transparent for the one that takes colors away.

 public:
  QString name;
  QColor color;
};

// Gives a color to objects, parts and faces that are clicked (CO2), or to all that is selected. In
// a Bambu Studio project, the colors are its filaments (CO3). Each click is one undo step.
class ColorTool : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(mulciber::DocumentModel* document READ document WRITE setDocument NOTIFY
                 documentChanged REQUIRED)
  Q_PROPERTY(bool isActive READ isActive WRITE setActive NOTIFY changed)
  Q_PROPERTY(QList<mulciber::ColorItem> colors READ colors NOTIFY colorsChanged)
  // A number in `colors`.
  Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY changed)
  // The document isn't limited to filaments, so chooseColor() works.
  Q_PROPERTY(bool isFree READ isFree NOTIFY colorsChanged)
  // What a click colors, a number from Target.
  Q_PROPERTY(int target READ target WRITE setTarget NOTIFY changed)
  // A face ends at edges that are sharper than this, in degrees.
  Q_PROPERTY(double angle READ angle WRITE setAngle NOTIFY changed)
  // Whether faces that have a color keep it when their object or part gets one.
  Q_PROPERTY(bool keepsPainting READ keepsPainting WRITE setKeepsPainting NOTIFY changed)
  // Why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)

 public:
  // QML needs a capital at the start.
  enum class Target { Object, Part, Face };  // NOLINT(readability-identifier-naming)
  Q_ENUM(Target)

  explicit ColorTool(QObject* parent = nullptr);

  DocumentModel* document() const { return document_; }
  void setDocument(DocumentModel* document);
  bool isActive() const { return is_active_; }
  void setActive(bool active);
  const QList<ColorItem>& colors() const { return colors_; }
  int current() const { return current_; }
  void setCurrent(int index);
  bool isFree() const { return !has_filaments_; }
  int target() const { return static_cast<int>(target_); }
  void setTarget(int target);
  double angle() const { return angle_; }
  void setAngle(double degrees);
  bool keepsPainting() const { return keeps_painting_; }
  void setKeepsPainting(bool keeps);
  QString problem() const { return problem_; }

  // Adds a color to the list, or replaces the one that was added before, and uses it.
  Q_INVOKABLE void chooseColor(const QColor& color);
  // Colors the selected objects, or the selected part.
  Q_INVOKABLE void colorSelection();

  // What is under the pointer.
  void Hover(const std::optional<PickHit>& hit);
  void Click(const PickHit& hit);

  // What a click would color, to show in the view.
  const std::optional<SurfaceArea>& hovered_area() const { return hovered_area_; }
  std::optional<Bounds> HoveredBounds() const;

 signals:
  void documentChanged();
  void changed();
  void colorsChanged();

 private:
  void UpdateColors();
  void Forget();
  ColorChoice Choice() const;
  // Looks at the face under the pointer again if it isn't the same.
  void UpdateArea();
  void UseWaitingClick();
  void ColorFace(const PickHit& hit, const SurfaceArea& area);
  void ColorWhole(const std::vector<InstanceId>& copies, std::optional<std::size_t> part);
  bool CanEdit(ObjectId object);

  QPointer<DocumentModel> document_;
  bool is_active_ = false;
  bool has_filaments_ = false;
  QList<ColorItem> colors_;
  std::optional<QColor> own_color_;
  int current_ = 1;
  Target target_ = Target::Object;
  double angle_ = 30;
  bool keeps_painting_ = true;
  QString problem_;
  FeatureCache features_;
  std::optional<PickHit> hovered_hit_;
  std::optional<PickHit> waiting_click_;  // Until the features are ready.
  // Of the triangle in `area_hit_`.
  std::optional<SurfaceArea> hovered_area_;
  std::optional<PickHit> area_hit_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_COLOR_TOOL_H_
