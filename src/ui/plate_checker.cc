#include "plate_checker.h"

#include <QFuture>
#include <QPromise>
#include <QThreadPool>
#include <cstddef>
#include <utility>

namespace mulciber {

void PlateChecker::Update(const ScenePtr& scene) {
  if (is_running_) {
    next_ = scene;
  } else {
    Start(scene);
  }
}

void PlateChecker::Start(const ScenePtr& scene) {
  is_running_ = true;
  const auto promise = std::make_shared<QPromise<Result>>();
  promise->future().then(this, [this](const Result& result) {
    is_running_ = false;
    // Even if something newer waits, so that a long drag of changes shows something.
    result_ = result;
    emit checked();
    if (const ScenePtr next = std::exchange(next_, nullptr)) {
      Start(next);
    }
  });
  promise->start();
  QThreadPool::globalInstance()->start([promise, scene, usage = usage_] {
    Result result;
    result.usage = usage->Of(*scene);
    for (const Object& object : scene->objects) {
      for (std::size_t i = 0; i < object.instances.size(); ++i) {
        const PlateFault fault = FaultOf(*scene, object, object.instances[i]);
        if (fault != PlateFault::kNone) {
          result.faults.emplace(InstanceId{object.id, i}, fault);
        }
      }
    }
    promise->addResult(std::move(result));
    promise->finish();
  });
}

}  // namespace mulciber
