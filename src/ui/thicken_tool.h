#ifndef MULCIBER_UI_THICKEN_TOOL_H_
#define MULCIBER_UI_THICKEN_TOOL_H_

#include <QString>
#include <QtQmlIntegration>
#include <array>
#include <optional>
#include <vector>

#include "core/document/thicken_objects.h"
#include "object_change_tool.h"
#include "shown_places.h"

namespace mulciber {

// Gives the open surfaces of the selected objects a thickness (AR20 to AR22). The thickness stays
// for the next objects.
class ThickenTool : public ObjectChangeTool {
  Q_OBJECT
  QML_ELEMENT
  // In millimeters.
  Q_PROPERTY(double thickness READ thickness WRITE setThickness NOTIFY changed)
  // Away from the hollow side.
  Q_PROPERTY(bool otherSide READ otherSide WRITE setOtherSide NOTIFY changed)
  // The old surface may be cut where there is no room.
  Q_PROPERTY(bool mayCut READ mayCut WRITE setMayCut NOTIFY changed)
  // There are places with less room or none, which are marked.
  Q_PROPERTY(bool hasMarkedPlace READ hasMarkedPlace NOTIFY changed)

 public:
  explicit ThickenTool(QObject* parent = nullptr) : ObjectChangeTool(parent) {}

  double thickness() const { return thickness_; }
  void setThickness(double millimeters);
  bool otherSide() const { return other_side_; }
  void setOtherSide(bool other_side);
  bool mayCut() const { return may_cut_; }
  void setMayCut(bool may_cut);
  // Also says why it can't be done, if the places are known.
  QString summary() const override;
  bool hasMarkedPlace() const { return marked_place().has_value(); }

  // To show in the view.
  std::optional<MarkedPlace> marked_place() const;
  std::shared_ptr<const std::vector<Facet>> marked() const;  // Null if there are none.
  std::shared_ptr<const std::vector<std::array<Vec3d, 2>>> marked_border() const;
  std::vector<std::array<Vec3d, 2>> arrows() const;

 protected:
  Job MakeJob() const override;
  QString name() const override { return tr("Thicken"); }
  QString TextOf(ObjectChangeError error) const override;
  void ObjectsChanged() override;

 private:
  // For the settings now, or null.
  std::shared_ptr<const ThickenedObjects> Thickened() const;

  double thickness_ = 2;
  bool other_side_ = false;
  bool may_cut_ = false;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_THICKEN_TOOL_H_
