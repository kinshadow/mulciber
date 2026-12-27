#include "feature_cache.h"

#include <algorithm>
#include <utility>

#include "background.h"

namespace mulciber {

MeshPtr FeatureCache::MeshOf(const Scene& scene, const PickHit& hit) {
  const auto object = std::ranges::find(scene.objects, hit.instance.object, &Object::id);
  return object != scene.objects.end() && hit.part < object->parts.size()
             ? object->parts[hit.part].mesh
             : nullptr;
}

std::optional<Feature> FeatureCache::At(const Scene& scene, const PickedPlace& place,
                                        bool only_points) {
  const PickHit& hit = place.hit;
  const auto object = std::ranges::find(scene.objects, hit.instance.object, &Object::id);
  const MeshPtr mesh = MeshOf(scene, hit);
  if (!mesh || hit.instance.index >= object->instances.size()) {
    return std::nullopt;
  }
  const auto [entry, is_new] = features_.try_emplace(mesh);
  if (is_new) {
    RunInBackground<Features>(
        this, [mesh] { return std::make_shared<const MeshFeatures>(mesh); },
        [this, mesh](const Features& features) {
          const auto waiting = features_.find(mesh);
          if (waiting != features_.end()) {  // Otherwise it is no longer needed.
            waiting->second = features;
            emit ready();
          }
        });
  }
  if (!entry->second) {
    return std::nullopt;
  }
  const Matrix4 world = scene.WorldTransform(object->instances[hit.instance.index]) *
                        object->parts[hit.part].transform;
  return only_points ? entry->second->PointAt(hit.triangle, hit.point, world, place.reach_mm)
                     : entry->second->At(hit.triangle, hit.point, world, place.reach_mm);
}

void FeatureCache::KeepOnly(const Scene& scene) {
  std::map<MeshPtr, Features> kept;
  for (const Object& object : scene.objects) {
    for (const Part& part : object.parts) {
      if (auto known = features_.extract(part.mesh)) {
        kept.insert(std::move(known));
      }
    }
  }
  features_ = std::move(kept);
}

}  // namespace mulciber
