#ifndef MULCIBER_UI_SMOOTH_TOOL_H_
#define MULCIBER_UI_SMOOTH_TOOL_H_

#include <QString>
#include <QtQmlIntegration>

#include "object_change_tool.h"

namespace mulciber {

// Evens out the surface of the selected objects (ME2). The strength stays for the next objects.
class SmoothTool : public ObjectChangeTool {
  Q_OBJECT
  QML_ELEMENT
  // From 1 to 100.
  Q_PROPERTY(int strength READ strength WRITE setStrength NOTIFY changed)

 public:
  explicit SmoothTool(QObject* parent = nullptr) : ObjectChangeTool(parent) {}

  int strength() const { return strength_; }
  void setStrength(int percent);
  // How far the surface moves.
  QString summary() const override;

 protected:
  Job MakeJob() const override;
  QString name() const override { return tr("Smooth Surface"); }
  QString TextOf(ObjectChangeError error) const override;
  void ObjectsChanged() override;

 private:
  int strength_ = 25;
  bool has_few_triangles_ = false;  // So few that little can happen.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SMOOTH_TOOL_H_
