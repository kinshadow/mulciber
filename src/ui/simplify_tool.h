#ifndef MULCIBER_UI_SIMPLIFY_TOOL_H_
#define MULCIBER_UI_SIMPLIFY_TOOL_H_

#include <QString>
#include <QtQmlIntegration>

#include "core/document/simplify_objects.h"
#include "object_change_tool.h"

namespace mulciber {

// Makes the selected objects of fewer triangles (ME1). The largest change stays for the next
// objects.
class SimplifyTool : public ObjectChangeTool {
  Q_OBJECT
  QML_ELEMENT
  // Ends at a number of triangles, and otherwise at a distance.
  Q_PROPERTY(bool byCount READ byCount WRITE setByCount NOTIFY changed)
  // How far the surface may move, in millimeters.
  Q_PROPERTY(double change READ change WRITE setChange NOTIFY changed)
  // Of all selected objects together. Half of what they have, until another is chosen.
  Q_PROPERTY(int count READ count WRITE setCount NOTIFY changed)

 public:
  explicit SimplifyTool(QObject* parent = nullptr) : ObjectChangeTool(parent) {}

  bool byCount() const { return by_count_; }
  void setByCount(bool by_count);
  double change() const { return change_mm_; }
  void setChange(double millimeters);
  int count() const { return count_; }
  void setCount(int count);
  // Counts before and after, and the change.
  QString summary() const override;

 protected:
  Job MakeJob() const override;
  QString name() const override { return tr("Simplify"); }
  QString TextOf(ObjectChangeError error) const override;
  void ObjectsChanged() override;

 private:
  bool by_count_ = false;
  double change_mm_ = 0.05;
  int count_ = 0;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SIMPLIFY_TOOL_H_
