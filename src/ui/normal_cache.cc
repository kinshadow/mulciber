#include "normal_cache.h"

#include <cstddef>
#include <map>
#include <utility>

#include "background.h"

namespace mulciber {

void NormalCache::Update(const ScenePtr& scene) {
  if (scene == scene_) {
    return;
  }
  scene_ = scene;
  // So few take no time that is noticed. It keeps a shape from flickering while its size changes.
  constexpr std::size_t kMostAtOnce = 20'000;
  std::size_t calculated = 0;
  std::map<MeshPtr, SmoothNormalsPtr> kept;
  bool is_changed = false;
  for (const Object& object : scene->objects) {
    for (const Part& part : object.parts) {
      const MeshPtr& mesh = part.mesh;
      if (kept.contains(mesh)) {
        continue;
      }
      if (auto known = found_.extract(mesh)) {
        kept.insert(std::move(known));
        continue;
      }
      is_changed = true;
      calculated += mesh->triangles().size();
      if (calculated <= kMostAtOnce) {
        kept.emplace(mesh, std::make_shared<const SmoothNormals>(MakeSmoothNormals(*mesh)));
        continue;
      }
      kept.emplace(mesh, nullptr);
      RunInBackground<SmoothNormalsPtr>(
          this, [mesh] { return std::make_shared<const SmoothNormals>(MakeSmoothNormals(*mesh)); },
          [this, mesh](const SmoothNormalsPtr& normals) {
            const auto waiting = found_.find(mesh);
            if (waiting != found_.end()) {  // Otherwise it is no longer needed.
              waiting->second = normals;
              normals_ = std::make_shared<const MeshNormals>(found_);
              emit ready();
            }
          });
    }
  }
  is_changed = is_changed || !found_.empty();  // What is left isn't shown any more.
  found_ = std::move(kept);
  if (is_changed) {
    normals_ = std::make_shared<const MeshNormals>(found_);
  }
}

void NormalCache::Clear() {
  scene_.reset();
  normals_.reset();
  found_.clear();
}

}  // namespace mulciber
