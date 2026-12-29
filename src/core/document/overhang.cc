#include "core/document/overhang.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "core/document/printed_surface.h"

namespace mulciber {
namespace {

constexpr std::size_t kTenths = 900;

// So that rounding doesn't put an angle in the tenth below.
constexpr double kRounding = 1e-3;

}  // namespace

void Overhangs::Add(double degrees, double area_mm2) {
  areas_.resize(kTenths);
  const double tenth = std::clamp(std::floor(degrees * 10 + kRounding), 0.0, kTenths - 1.0);
  areas_[static_cast<std::size_t>(tenth)] += area_mm2;
}

double Overhangs::AreaFlatterThan(double degrees) const {
  double sum = 0;
  for (std::size_t i = 0; i < areas_.size() && static_cast<double>(i) + kRounding < degrees * 10;
       ++i) {
    sum += areas_[i];
  }
  return sum;
}

std::optional<Overhangs> FindOverhangs(const Object& object, const Matrix4& world, double ground_mm,
                                       SolidProgress& progress) {
  const auto solid = FindPrintedSolid(object, world, progress);
  if (!solid) {
    return std::nullopt;
  }
  Overhangs result;
  const double level = ground_mm + kLyingMm;
  for (const Facet& facet : solid->facets) {
    const Vec3d normal = Cross(facet[1] - facet[0], facet[2] - facet[0]);
    if (normal.z >= 0 || std::max({facet[0].z, facet[1].z, facet[2].z}) <= level) {
      continue;
    }
    const double sideways = std::hypot(normal.x, normal.y);
    result.Add(std::atan2(sideways, -normal.z) * 180 / std::numbers::pi, Length(normal) / 2);
  }
  return result;
}

}  // namespace mulciber
