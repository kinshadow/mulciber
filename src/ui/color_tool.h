#ifndef MULCIBER_UI_COLOR_TOOL_H_
#define MULCIBER_UI_COLOR_TOOL_H_

#include <QColor>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/coloring.h"
#include "core/document/paint_brush.h"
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

// Gives a color to objects, parts and faces that are clicked (CO2), to what a brush goes over
// (CO4), or to all that is selected. In a Bambu Studio project, the colors are its filaments (CO3).
// Each click or stroke is one undo step.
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
  // How wide the brush is on the surface, in millimeters.
  Q_PROPERTY(double brushSize READ brushSize WRITE setBrushSize NOTIFY changed)
  // Whether faces that have a color keep it when their object or part gets one.
  Q_PROPERTY(bool keepsPainting READ keepsPainting WRITE setKeepsPainting NOTIFY changed)
  // The next click takes the color that is there instead of giving one (CO10), and what color is
  // under the pointer until then.
  Q_PROPERTY(bool isSampling READ isSampling WRITE setSampling NOTIFY changed)
  Q_PROPERTY(QString sample READ sample NOTIFY changed)
  // For changing the list (CO11, CO12). In a project, these are the colors of its filaments, which
  // can't be added or removed.
  Q_PROPERTY(QStringList presets READ presets CONSTANT)
  Q_PROPERTY(bool canAdd READ canAdd NOTIFY colorsChanged)
  Q_PROPERTY(bool canRemove READ canRemove NOTIFY colorsChanged)
  Q_PROPERTY(bool canRestore READ canRestore NOTIFY changed)
  // Why the last click did nothing. Often empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)

 public:
  // QML needs a capital at the start.
  enum class Target { Object, Part, Face, Brush };  // NOLINT(readability-identifier-naming)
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
  double brushSize() const { return brush_size_; }
  void setBrushSize(double millimeters);
  bool keepsPainting() const { return keeps_painting_; }
  void setKeepsPainting(bool keeps);
  QString problem() const { return problem_; }
  bool isSampling() const { return is_sampling_; }
  void setSampling(bool sampling);
  QString sample() const;
  static QStringList presets();
  bool canAdd() const;
  bool canRemove() const;
  bool canRestore() const;

  // Adds a color to the list, or replaces the one that was added before, and uses it.
  Q_INVOKABLE void chooseColor(const QColor& color);
  // These change the list itself. `index` is a number in `colors`.
  Q_INVOKABLE void changeColor(int index, const QColor& color);
  // Returns its number in `colors`.
  Q_INVOKABLE int addColor(const QColor& color);
  Q_INVOKABLE void removeColor(int index);
  // A number in `presets`. Filaments that it has no color for keep theirs.
  Q_INVOKABLE void usePreset(int preset);
  // The filaments get the colors that they have in the file.
  Q_INVOKABLE void restoreColors();
  // Colors the selected objects, or the selected part.
  Q_INVOKABLE void colorSelection();

  // For a number in `colors`.
  ColorChoice ChoiceAt(int index) const;

  // What is under the pointer.
  void Hover(const std::optional<PickHit>& hit);
  void Click(const PickHit& hit);

  // A drag paints.
  bool CanBrush() const { return is_active_ && target_ == Target::Brush && !is_sampling_; }
  // Starts painting, or taking painting away if it `removes`. Afterwards, a stroke ends with
  // FinishStroke() or CancelStroke(), or by another change.
  void StartStroke(const PickHit& hit, bool removes);
  // Nothing if the brush isn't over anything.
  void StrokeTo(const std::optional<PickHit>& hit);
  void FinishStroke();
  // False if there is no stroke.
  bool CancelStroke();
  // What the document would be if the stroke ended now. Null if there is none.
  const ScenePtr& stroke_scene();

  // What a click would color, to show in the view.
  const std::optional<SurfaceArea>& hovered_area() const { return hovered_area_; }
  std::optional<Bounds> HoveredBounds() const;

 signals:
  void documentChanged();
  void changed();
  void colorsChanged();

 private:
  // On one part.
  struct PartStroke {
    InstanceId copy;
    std::size_t part = 0;
    PaintStroke stroke;
  };
  struct Stroke {
    Scene scene;  // With the color in its list.
    std::size_t state = 0;
    std::vector<PartStroke> parts;
    std::optional<PickHit> last;
    // Until the features are ready.
    std::vector<std::optional<PickHit>> waiting;
    ScenePtr preview;  // Null if it isn't up to date.
  };

  void AddToStroke(Stroke& stroke, const PickHit& hit);
  // Paints what waits. False if the features aren't ready yet.
  bool UseWaitingSpots(Stroke& stroke);
  void UpdateColors();
  void Forget();
  ColorChoice Choice() const { return ChoiceAt(current_); }
  // The color that `hit` has, as a number in `colors` or as a color that isn't there.
  std::variant<int, QColor> ColorOf(const PickHit& hit) const;
  std::optional<int> IndexOf(const QColor& color) const;
  void Sample(const PickHit& hit);
  // The list without what was added for a while.
  QList<QColor> OwnColors() const;
  void SetOwnColors(const QList<QColor>& colors);
  void SetFilaments(const std::vector<Color>& filaments);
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
  double brush_size_ = 4;
  std::optional<Stroke> stroke_;
  bool finishes_stroke_ = false;  // The button is up, and something still waits.
  bool keeps_painting_ = true;
  bool is_sampling_ = false;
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
