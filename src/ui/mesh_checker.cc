#include "mesh_checker.h"

#include <QFuture>
#include <QPromise>
#include <QThreadPool>
#include <utility>

#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"

namespace mulciber {

MeshChecker::MeshChecker(QObject* parent) : QObject(parent) {
  constexpr int kPublishDelayMs = 30;
  publish_timer_.setSingleShot(true);
  publish_timer_.setInterval(kPublishDelayMs);
  connect(&publish_timer_, &QTimer::timeout, this, &MeshChecker::Publish);
}

MeshChecker::~MeshChecker() {
  for (const auto& [mesh, stop] : running_) {
    *stop = true;
  }
}

void MeshChecker::Update(const Scene& scene) {
  wanted_.clear();
  for (const Object& object : scene.objects) {
    for (const Part& part : object.parts) {
      wanted_.insert(part.mesh);
    }
  }
  std::erase_if(results_, [this](const auto& entry) { return !wanted_.contains(entry.first); });
  std::erase_if(running_, [this](const auto& entry) {
    const bool is_done = !wanted_.contains(entry.first);
    if (is_done) {
      *entry.second = true;
    }
    return is_done;
  });
  for (const MeshPtr& mesh : wanted_) {
    if (!results_.contains(mesh) && !running_.contains(mesh)) {
      Start(mesh);
    }
  }
}

void MeshChecker::Start(const MeshPtr& mesh) {
  // The quick checks are shown while the search for crossings goes on.
  const auto quick = std::make_shared<QPromise<Report>>();
  const auto complete = std::make_shared<QPromise<Report>>();
  const auto stop = std::make_shared<std::atomic_bool>(false);
  running_[mesh] = stop;
  quick->future().then(this, [this, mesh, stop](const Report& report) {
    if (!*stop) {
      Receive(mesh, report);
    }
  });
  complete->future().then(this, [this, mesh, stop](const Report& report) {
    if (!*stop) {
      running_.erase(mesh);
      Receive(mesh, report);
    }
  });
  quick->start();
  complete->start();
  QThreadPool::globalInstance()->start([quick, complete, stop, mesh] {
    MeshReport report = CheckMesh(*mesh);
    quick->addResult(std::make_shared<const MeshReport>(report));
    quick->finish();
    CrossingOptions options;
    options.is_inside_out = report.is_inside_out;
    options.should_stop = [stop] { return stop->load(); };
    report.crossings = FindCrossings(*mesh, options);
    complete->addResult(std::make_shared<const MeshReport>(std::move(report)));
    complete->finish();
  });
}

void MeshChecker::Receive(const MeshPtr& mesh, const Report& report) {
  results_[mesh] = report;
  if (!publish_timer_.isActive()) {
    publish_timer_.start();
  }
}

void MeshChecker::Publish() {
  reports_ = std::make_shared<const MeshReports>(results_);
  emit checked();
}

}  // namespace mulciber
