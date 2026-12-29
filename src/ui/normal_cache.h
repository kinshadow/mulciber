#ifndef MULCIBER_UI_NORMAL_CACHE_H_
#define MULCIBER_UI_NORMAL_CACHE_H_

#include <QObject>
#include <memory>

#include "render/viewport_renderer.h"

namespace mulciber {

// The directions for smooth shading of all meshes that are shown (VI13). Those of large meshes are
// calculated in the background, and until then they look flat.
class NormalCache : public QObject {
  Q_OBJECT

 public:
  using QObject::QObject;

  // Starts what is missing, and forgets the meshes that aren't in the scene.
  void Update(const ScenePtr& scene);
  void Clear();
  // Null if there are none.
  const std::shared_ptr<const MeshNormals>& normals() const { return normals_; }

 signals:
  void ready();

 private:
  ScenePtr scene_;  // Of the last update.
  std::shared_ptr<const MeshNormals> normals_;
  std::map<MeshPtr, SmoothNormalsPtr> found_;  // Null while they are being calculated.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_NORMAL_CACHE_H_
