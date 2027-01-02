#ifndef MULCIBER_UI_OFFSET_TOOL_H_
#define MULCIBER_UI_OFFSET_TOOL_H_

#include <QString>
#include <QtQmlIntegration>
#include <memory>

#include "core/document/offset_objects.h"
#include "object_change_tool.h"

namespace mulciber {

// Makes the selected objects larger or smaller by an exact distance (DT14). The settings stay for
// the next objects.
class OffsetTool : public ObjectChangeTool {
  Q_OBJECT
  QML_ELEMENT
  // How far the surface moves, in millimeters. Always above 0.
  Q_PROPERTY(double distance READ distance WRITE setDistance NOTIFY changed)
  Q_PROPERTY(bool shrinks READ shrinks WRITE setShrinks NOTIFY changed)

 public:
  explicit OffsetTool(QObject* parent = nullptr) : ObjectChangeTool(parent) {}

  double distance() const { return distance_mm_; }
  void setDistance(double millimeters);
  bool shrinks() const { return shrinks_; }
  void setShrinks(bool shrinks);
  QString summary() const override;

 protected:
  Job MakeJob() const override;
  QString name() const override { return shrinks_ ? tr("Shrink") : tr("Grow"); }
  QString TextOf(ObjectChangeError error) const override;
  void ObjectsChanged() override;

 private:
  double distance_mm_ = 0.2;
  bool shrinks_ = false;
  bool has_several_parts_ = false;  // Some object has.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_OFFSET_TOOL_H_
