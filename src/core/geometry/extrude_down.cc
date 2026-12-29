#include "core/geometry/extrude_down.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

#include "core/geometry/joined_vertices.h"
#include "core/geometry/plane_section.h"

namespace mulciber {
namespace {

// The triangles on the plane that look down. They go down to the ground, and walls take their
// place.
std::vector<bool> FindBottom(const SolidMesh& above, const MeshPlane& plane) {
  const Mesh& mesh = *above.mesh;
  const Vec3d size = mesh.bounds().maximum - mesh.bounds().minimum;
  const Vec3d corner = mesh.bounds().center();
  // Files are rounded.
  constexpr double kRounding = 1e-6;
  const double tolerance = (1 + Length(size) + Length(corner)) * kRounding * Length(plane.normal);
  std::vector<bool> result(mesh.triangles().size());
  for (std::size_t i = 0; i < result.size(); ++i) {
    const Triangle& t = mesh.triangles()[i];
    const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
    const Vec3d normal = Cross(ToDouble(mesh.vertices()[t[1]]) - a,  //
                               ToDouble(mesh.vertices()[t[2]]) - a);
    result[i] = above.origins[i].mesh == 1 ||
                (Dot(normal, plane.normal) < 0 && std::ranges::all_of(t, [&](std::uint32_t c) {
                   return std::abs(plane.HeightOf(mesh.vertices()[c])) <= tolerance;
                 }));
  }
  return result;
}

// Corners that belong together.
class Groups {
 public:
  explicit Groups(std::size_t count) : parents_(count) {
    std::iota(parents_.begin(), parents_.end(), std::size_t{0});
  }
  std::size_t Of(std::size_t corner) {
    while (parents_[corner] != corner) {
      parents_[corner] = parents_[parents_[corner]];
      corner = parents_[corner];
    }
    return corner;
  }
  void Join(std::size_t a, std::size_t b) { parents_[Of(a)] = Of(b); }

 private:
  std::vector<std::size_t> parents_;
};

// Moves the bottom by `way`, and adds walls between its old outline and the new one. Nothing if the
// outline isn't clear, as can happen if the mesh isn't a solid.
std::optional<SolidMesh> WithBottomMoved(const SolidMesh& above, const std::vector<bool>& is_bottom,
                                         const Vec3d& way) {
  const std::vector<Triangle> old(above.mesh->triangles().begin(), above.mesh->triangles().end());
  std::vector<Vec3f> vertices(above.mesh->vertices().begin(), above.mesh->vertices().end());
  const std::vector<std::uint32_t> joined = JoinVertices(above.mesh->vertices());

  // The sides of the bottom triangles, by the places where they start and end. A corner has the
  // number 3 * triangle + k, and so has the side that starts there.
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::size_t> sides;
  const auto next = [](std::size_t corner) { return corner % 3 == 2 ? corner - 2 : corner + 1; };
  const auto vertex = [&old](std::size_t corner) { return old[corner / 3].at(corner % 3); };
  for (std::size_t corner = 0; corner < old.size() * 3; ++corner) {
    if (is_bottom[corner / 3] &&
        !sides.emplace(std::pair(joined[vertex(corner)], joined[vertex(next(corner))]), corner)
             .second) {
      return std::nullopt;
    }
  }
  // Where two areas only touch at a corner, each gets its own one below. Otherwise four walls would
  // share an edge there.
  Groups groups(old.size() * 3);
  const auto across = [&](const std::pair<std::uint32_t, std::uint32_t>& side) {
    return sides.find({side.second, side.first});
  };
  for (const auto& [side, corner] : sides) {
    if (const auto other = across(side); other != sides.end()) {
      groups.Join(corner, next(other->second));
      groups.Join(next(corner), other->second);
    }
  }
  std::map<std::size_t, std::uint32_t> lower;
  const auto below = [&](std::size_t corner) {
    const auto [found, is_new] =
        lower.try_emplace(groups.Of(corner), static_cast<std::uint32_t>(vertices.size()));
    if (is_new) {
      vertices.push_back(ToFloat(ToDouble(vertices[vertex(corner)]) + way));
    }
    return found->second;
  };

  std::vector<Triangle> triangles = old;
  std::vector<SolidTriangle> origins = above.origins;
  constexpr SolidTriangle kNew{1, 0};
  for (std::size_t i = 0; i < old.size(); ++i) {
    if (is_bottom[i]) {
      triangles[i] = {below(3 * i), below(3 * i + 1), below(3 * i + 2)};
      origins[i] = kNew;
    }
  }
  for (const auto& [side, corner] : sides) {
    if (across(side) == sides.end()) {
      const std::uint32_t a = vertex(corner);
      const std::uint32_t b = vertex(next(corner));
      const std::uint32_t low_a = below(corner);
      const std::uint32_t low_b = below(next(corner));
      triangles.push_back({a, b, low_b});
      triangles.push_back({a, low_b, low_a});
      origins.insert(origins.end(), 2, kNew);
    }
  }
  auto made = Mesh::Create(std::move(vertices), std::move(triangles));
  if (!std::holds_alternative<MeshPtr>(made)) {
    return std::nullopt;
  }
  return SolidMesh{std::get<MeshPtr>(std::move(made)), std::move(origins)};
}

}  // namespace

std::variant<ExtrudedDown, SolidError> ExtrudeDown(const MeshPtr& mesh, const Matrix4& world,
                                                   double height_mm, double ground_mm,
                                                   SolidProgress& progress) {
  const std::optional<Matrix4> to_mesh = world.Inverse();
  const std::optional<MeshPlane> plane = PlaneForMesh(world, {0, 0, height_mm}, {0, 0, 1});
  if (!to_mesh || !plane) {
    return SolidError{};
  }
  const PlaneSides sides = SidesOf(*mesh, *plane);
  if (!sides.has_above) {
    return ExtrudedDown{ExtrudedDown::Kind::kGone, {}};
  }
  SolidMesh above;
  if (sides.has_below) {
    auto split = SplitByPlane({.mesh = mesh, .transform = {}, .is_traced = true},
                              plane->normal * (plane->height / Dot(plane->normal, plane->normal)),
                              plane->normal, progress);
    if (const auto* error = std::get_if<SolidError>(&split)) {
      return *error;
    }
    above = std::move(std::get<SplitMesh>(split).above);
    if (!above.mesh) {
      return ExtrudedDown{ExtrudedDown::Kind::kGone, {}};
    }
  } else {
    above.mesh = mesh;
    for (std::uint32_t i = 0; i < mesh->triangles().size(); ++i) {
      above.origins.push_back({0, i});
    }
  }
  const std::vector<bool> is_bottom = FindBottom(above, *plane);
  // Less than this is only rounding.
  constexpr double kNothingMm = 1e-4;
  const bool is_extended =
      height_mm - ground_mm > kNothingMm && std::ranges::find(is_bottom, true) != is_bottom.end();
  if (is_extended) {
    std::optional<SolidMesh> extended =
        WithBottomMoved(above, is_bottom, to_mesh->TransformVector({0, 0, ground_mm - height_mm}));
    if (!extended) {
      return SolidError{SolidError::Kind::kNotSolid, 0};
    }
    above = *std::move(extended);
  } else if (!sides.has_below) {
    return ExtrudedDown{};
  }
  return ExtrudedDown{ExtrudedDown::Kind::kChanged, std::move(above)};
}

}  // namespace mulciber
