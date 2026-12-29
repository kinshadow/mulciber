#ifndef MULCIBER_UI_EXTRUDE_TOOL_H_
#define MULCIBER_UI_EXTRUDE_TOOL_H_

#include <QString>
#include <QtQmlIntegration>

#include "object_change_tool.h"

namespace mulciber {

// Removes what is below a height of the selected objects, and goes straight down from the outline
// there to the plate (ME6).
class ExtrudeTool : public ObjectChangeTool {
  Q_OBJECT
  QML_ELEMENT
  // Above the plate, in millimeters. A tenth of the way up when other objects are selected.
  Q_PROPERTY(double height READ height WRITE setHeight NOTIFY changed)
  // From the lowest to the highest place of the objects.
  Q_PROPERTY(double lowest READ lowest NOTIFY changed)
  Q_PROPERTY(double highest READ highest NOTIFY changed)

 public:
  explicit ExtrudeTool(QObject* parent = nullptr) : ObjectChangeTool(parent) {}

  double height() const { return height_mm_; }
  void setHeight(double millimeters);
  double lowest() const { return lowest_mm_; }
  double highest() const { return highest_mm_; }
  QString summary() const override;

 protected:
  Job MakeJob() const override;
  QString name() const override { return tr("Extrude Down"); }
  QString TextOf(ObjectChangeError error) const override;
  void ObjectsChanged() override;

 private:
  double height_mm_ = 0;
  double lowest_mm_ = 0;
  double highest_mm_ = 0;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_EXTRUDE_TOOL_H_
