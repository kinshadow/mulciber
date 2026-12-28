#include "core/document/fit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

#include "core/document/arrange.h"
#include "core/document/printed_surface.h"
#include "core/geometry/near_surface.h"

namespace mulciber {
namespace {

// Less than this is only rounding.
constexpr double kTouchingMm = 0.002;

Bounds Grown(const Bounds& bounds, double margin) {
  const Vec3d around{margin, margin, margin};
  return {bounds.minimum - around, bounds.maximum + around};
}

bool Meet(const Bounds& a, const Bounds& b) {
  return a.minimum.x <= b.maximum.x && b.minimum.x <= a.maximum.x && a.minimum.y <= b.maximum.y &&
         b.minimum.y <= a.maximum.y && a.minimum.z <= b.maximum.z && b.minimum.z <= a.maximum.z;
}

Bounds BoundsOf(const Facet& facet) {
  Bounds result{facet[0], facet[0]};
  for (const Vec3d& corner : facet) {
    result = result.MergedWith({corner, corner});
  }
  return result;
}

double AreaOf(std::span<const Facet> facets) {
  double area = 0;
  for (const Facet& facet : facets) {
    area += Length(Cross(facet[1] - facet[0], facet[2] - facet[0])) / 2;
  }
  return area;
}

class FitChecker {
 public:
  FitChecker(const Scene& scene, const FitOptions& options, SolidProgress& progress)
      : scene_(scene), options_(options), progress_(progress) {}

  std::optional<std::vector<FitPair>> Check() {
    for (const Object& object : scene_.objects) {
      const bool is_printed =
          std::ranges::find(object.parts, PartRole::kNormal, &Part::role) != object.parts.end();
      for (std::size_t i = 0; is_printed && i < object.instances.size(); ++i) {
        const InstanceId id{object.id, i};
        if (!options_.left_out.contains(id)) {
          const Matrix4 world = scene_.WorldTransform(object.instances[i]);
          things_.push_back({id, &object, world, ExactBounds(object, world)});
        }
      }
    }
    std::vector<FitPair> result;
    for (std::size_t i = 0; i < things_.size(); ++i) {
      for (std::size_t j = i + 1; j < things_.size(); ++j) {
        const Thing& a = things_[i];
        const Thing& b = things_[j];
        const bool is_wanted = options_.selection.empty() || options_.selection.contains(a.id) ||
                               options_.selection.contains(b.id);
        if (!is_wanted || !Meet(Grown(a.bounds, options_.gap_mm), b.bounds)) {
          continue;
        }
        auto pair = CheckPair(i, j);
        if (progress_.is_canceled()) {
          return std::nullopt;
        }
        if (pair) {
          result.push_back(*std::move(pair));
        }
      }
    }
    std::ranges::stable_sort(result, {}, [](const FitPair& pair) {
      return std::tuple(pair.kind, -pair.overlap_mm3, pair.distance_mm);
    });
    return result;
  }

 private:
  struct Thing {
    InstanceId id;
    const Object* object;
    Matrix4 world;
    Bounds bounds;
  };

  static SolidGroup GroupOf(const Thing& thing) {
    SolidGroup group;
    for (const Part& part : thing.object->parts) {
      if (part.role == PartRole::kNormal) {
        group.added.push_back({part.mesh, thing.world * part.transform});
      } else if (part.role == PartRole::kNegative) {
        group.removed.push_back({part.mesh, thing.world * part.transform});
      }
    }
    return group;
  }

  // Only made when it is needed. Null if it was canceled.
  const std::vector<Facet>* SurfaceOf(std::size_t number) {
    const auto found = surfaces_.find(number);
    if (found != surfaces_.end()) {
      return &found->second;
    }
    auto solid = FindPrintedSolid(*things_[number].object, things_[number].world, progress_);
    return solid ? &surfaces_.emplace(number, std::move(solid->facets)).first->second : nullptr;
  }

  // What of one may be near the other.
  std::optional<std::vector<Facet>> SurfaceNear(std::size_t number, const Bounds& other) {
    const std::vector<Facet>* const all = SurfaceOf(number);
    if (all == nullptr) {
      return std::nullopt;
    }
    std::vector<Facet> result;
    const Bounds area = Grown(other, options_.gap_mm + kTouchingMm);
    std::ranges::copy_if(*all, std::back_inserter(result),
                         [&area](const Facet& facet) { return Meet(BoundsOf(facet), area); });
    return result;
  }

  std::optional<FitPair> CheckPair(std::size_t first, std::size_t second) {
    const Thing& a = things_[first];
    const Thing& b = things_[second];
    FitPair pair{.first = a.id, .second = b.id};
    const auto common =
        CombineGroups({GroupOf(a), GroupOf(b)}, BooleanOperation::kIntersect, progress_);
    if (progress_.is_canceled()) {
      return std::nullopt;
    }
    const auto* const solid = std::get_if<SolidMesh>(&common);
    pair.is_solid = solid != nullptr;
    if (solid != nullptr && solid->mesh) {
      Object overlap;
      overlap.parts.emplace_back().mesh = solid->mesh;
      AddPrintedSurface(overlap, {}, pair.surface);
      pair.overlap_mm3 = SolidVolume(*solid->mesh).value_or(0);
      // Faces that lie on each other can leave a skin that is only rounding.
      if (pair.overlap_mm3 > AreaOf(pair.surface) / 2 * kTouchingMm) {
        pair.kind = FitPair::Kind::kOverlap;
        return pair;
      }
      pair.overlap_mm3 = 0;
      pair.surface.clear();
    }
    const auto a_surface = SurfaceNear(first, b.bounds);
    const auto b_surface = a_surface ? SurfaceNear(second, a.bounds) : std::nullopt;
    if (!a_surface || !b_surface) {
      return std::nullopt;
    }
    const auto should_stop = [this] { return progress_.is_canceled(); };
    const auto nearest = NearestOf(*a_surface, *b_surface, should_stop);
    if (!nearest || nearest->Distance() > options_.gap_mm + kTouchingMm / 2) {
      return std::nullopt;
    }
    const bool touches = nearest->Distance() <= kTouchingMm;
    pair.kind = touches ? FitPair::Kind::kTouching : FitPair::Kind::kNear;
    pair.distance_mm = touches ? 0 : nearest->Distance();
    const Vec3d size = a.bounds.MergedWith(b.bounds).size();
    constexpr double kFineness = 500;
    const NearSurfaceOptions look{
        .distance_mm = options_.gap_mm + kTouchingMm / 2,
        .border_mm = std::max(options_.gap_mm / 2, std::max({size.x, size.y, size.z}) / kFineness),
        .should_stop = should_stop};
    for (const auto& [surface, other] :
         {std::pair(&*a_surface, &*b_surface), std::pair(&*b_surface, &*a_surface)}) {
      const auto found = FindNearSurface(*surface, *other, look);
      if (!found) {
        return std::nullopt;
      }
      pair.surface.insert(pair.surface.end(), found->facets.begin(), found->facets.end());
    }
    return pair;
  }

  const Scene& scene_;
  const FitOptions& options_;
  SolidProgress& progress_;
  std::vector<Thing> things_;
  std::map<std::size_t, std::vector<Facet>> surfaces_;  // By the number of the thing.
};

}  // namespace

std::optional<std::vector<FitPair>> CheckFit(const Scene& scene, const FitOptions& options,
                                             SolidProgress& progress) {
  return FitChecker(scene, options, progress).Check();
}

}  // namespace mulciber
