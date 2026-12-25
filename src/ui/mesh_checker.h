#ifndef MULCIBER_UI_MESH_CHECKER_H_
#define MULCIBER_UI_MESH_CHECKER_H_

#include <QObject>
#include <QTimer>
#include <memory>
#include <set>

#include "core/document/document.h"
#include "render/viewport_renderer.h"

namespace mulciber {

// Checks the meshes of a scene in the background, each of them once.
class MeshChecker : public QObject {
  Q_OBJECT

 public:
  explicit MeshChecker(QObject* parent = nullptr);

  // Starts checking what is new in `scene`, and forgets what is no longer in it.
  void Update(const Scene& scene);

  // Never null, and never changes. A mesh that isn't in it wasn't checked yet.
  const std::shared_ptr<const MeshReports>& reports() const { return reports_; }

 signals:
  // reports() has more in it.
  void checked();

 private:
  void Publish();

  std::shared_ptr<const MeshReports> reports_ = std::make_shared<const MeshReports>();
  MeshReports results_;       // Also has what wasn't published yet.
  std::set<MeshPtr> wanted_;  // All meshes of the scene.
  std::set<MeshPtr> running_;
  QTimer publish_timer_;  // So that a file with many small meshes doesn't cause as many updates.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_MESH_CHECKER_H_
