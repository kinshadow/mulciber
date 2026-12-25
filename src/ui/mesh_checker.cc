#include "mesh_checker.h"

#include <QFuture>
#include <QPromise>
#include <QThreadPool>
#include <utility>

#include "core/geometry/mesh_check.h"

namespace mulciber {

MeshChecker::MeshChecker(QObject* parent) : QObject(parent) {
  constexpr int kPublishDelayMs = 30;
  publish_timer_.setSingleShot(true);
  publish_timer_.setInterval(kPublishDelayMs);
  connect(&publish_timer_, &QTimer::timeout, this, &MeshChecker::Publish);
}

void MeshChecker::Update(const Scene& scene) {
  using Result = std::shared_ptr<const MeshReport>;

  wanted_.clear();
  for (const Object& object : scene.objects) {
    for (const Part& part : object.parts) {
      wanted_.insert(part.mesh);
    }
  }
  std::erase_if(results_, [this](const auto& entry) { return !wanted_.contains(entry.first); });
  for (const MeshPtr& mesh : wanted_) {
    if (results_.contains(mesh) || !running_.insert(mesh).second) {
      continue;
    }
    auto promise = std::make_shared<QPromise<Result>>();
    promise->future().then(this, [this, mesh](const Result& report) {
      running_.erase(mesh);
      if (wanted_.contains(mesh)) {
        results_[mesh] = report;
        if (!publish_timer_.isActive()) {
          publish_timer_.start();
        }
      }
    });
    promise->start();
    QThreadPool::globalInstance()->start([promise, mesh] {
      promise->addResult(std::make_shared<const MeshReport>(CheckMesh(*mesh)));
      promise->finish();
    });
  }
}

void MeshChecker::Publish() {
  reports_ = std::make_shared<const MeshReports>(results_);
  emit checked();
}

}  // namespace mulciber
