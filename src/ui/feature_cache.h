#ifndef MULCIBER_UI_FEATURE_CACHE_H_
#define MULCIBER_UI_FEATURE_CACHE_H_

#include <QObject>
#include <map>
#include <memory>
#include <optional>

#include "core/document/document.h"
#include "core/geometry/mesh_features.h"
#include "core/view/pick.h"

namespace mulciber {

// A place on the surface that is under the pointer, or was clicked.
struct PickedPlace {
  PickHit hit;
  double reach_mm = 0;  // Corners and edges that are this near count too.
};

// Tells what is where the user points. Each mesh is looked at once, in the background.
class FeatureCache : public QObject {
  Q_OBJECT

 public:
  using QObject::QObject;

  // The mesh that was hit. Null if it is gone.
  static MeshPtr MeshOf(const Scene& scene, const PickHit& hit);

  // Nothing if the mesh is gone, or wasn't looked at yet. Then that is started, and ready() comes
  // later.
  std::optional<Feature> At(const Scene& scene, const PickedPlace& place, bool only_points = false);
  // The same for MeshFeatures::AreaAt().
  std::optional<SurfaceArea> AreaAt(const Scene& scene, const PickHit& hit, double most_degrees);
  // What is known about the mesh itself. Null if At() would have nothing.
  std::shared_ptr<const MeshFeatures> FeaturesOf(const Scene& scene, const PickHit& hit);
  // Forgets the meshes that aren't in the scene.
  void KeepOnly(const Scene& scene);
  void Clear() { features_.clear(); }

 signals:
  void ready();

 private:
  using Features = std::shared_ptr<const MeshFeatures>;
  struct Found {
    Features features;  // Never null.
    Matrix4 world;
  };

  std::optional<Found> Find(const Scene& scene, const PickHit& hit);

  std::map<MeshPtr, Features> features_;  // Null while it is being made.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_FEATURE_CACHE_H_
