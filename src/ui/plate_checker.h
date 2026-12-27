#ifndef MULCIBER_UI_PLATE_CHECKER_H_
#define MULCIBER_UI_PLATE_CHECKER_H_

#include <QObject>
#include <map>
#include <memory>
#include <vector>

#include "core/document/document.h"
#include "core/document/plates.h"

namespace mulciber {

// Finds out in the background how plates are used.
class PlateChecker : public QObject {
  Q_OBJECT

 public:
  struct Result {
    std::vector<double> usage;                // Of each plate, from 0 to 1.
    std::map<InstanceId, PlateFault> faults;  // Copies without one aren't in it.
  };

  explicit PlateChecker(QObject* parent = nullptr) : QObject(parent) {}

  // If a check is running, only the newest scene is checked after it.
  void Update(const ScenePtr& scene);

  // Of the last scene that was checked, which may be an older one.
  const Result& result() const { return result_; }

 signals:
  void checked();

 private:
  void Start(const ScenePtr& scene);

  Result result_;
  ScenePtr next_;  // Null if nothing waits.
  bool is_running_ = false;
  // Used by one check at a time.
  std::shared_ptr<PlateUsage> usage_ = std::make_shared<PlateUsage>();
};

}  // namespace mulciber

#endif  // MULCIBER_UI_PLATE_CHECKER_H_
