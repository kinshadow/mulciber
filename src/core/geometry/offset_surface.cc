#include "core/geometry/offset_surface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <new>
#include <numeric>
#include <optional>
#include <span>
#include <utility>

#include "core/geometry/boolean.h"
#include "core/geometry/corner_move.h"
#include "core/geometry/flat_faces.h"
#include "core/geometry/outer_surface.h"
#include "core/geometry/parallel.h"
#include "core/geometry/shells.h"
#include "core/geometry/sides.h"
#include "core/geometry/surface_finder.h"
#include "core/geometry/swept_solid.h"

namespace mulciber {
namespace {

struct Canceled : std::exception {};

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

// Above that, sweeping would take minutes.
constexpr std::size_t kMostToSweep = 5000;

// Less than both of these may be nearer to the old surface than it should be.
constexpr double kLittle = 0.05;  // In mm².
constexpr double kLittlePart = 0.001;

struct Face {
  Vec3d normal;       // Out of the solid, with length 1. 0 if the face has no area.
  double weight = 0;  // From 0 to 1. Little if the normal is mostly rounding.
};

double AngleBetween(const Vec3d& a, const Vec3d& b) {
  return std::atan2(Length(Cross(a, b)), Dot(a, b));
}

// A solid can touch itself at a vertex or an edge. Then each side of that place gets a corner of
// its own. Returns the vertex that each of the new ones was.
std::vector<std::uint32_t> SplitWhereTouching(std::vector<Triangle>& triangles,
                                              std::size_t vertex_count, MemoryBudget& memory) {
  std::vector<std::uint32_t> roots(triangles.size() * 3);
  std::iota(roots.begin(), roots.end(), 0U);
  const auto root_of = [&roots](std::uint32_t corner) {
    while (roots[corner] != corner) {
      roots[corner] = roots[roots[corner]];
      corner = roots[corner];
    }
    return corner;
  };
  const auto across = SideTable(triangles, vertex_count, memory).Across(memory);
  for (Side side = 0; side < across.size(); ++side) {
    const Side other = across[side];
    if (other == kNoSide || other == kManySides) {
      continue;
    }
    // They go in opposite directions.
    roots[root_of(side)] = root_of(NextSide(other));
    roots[root_of(NextSide(side))] = root_of(other);
  }
  std::vector<std::uint32_t> first_roots(vertex_count, kNone);
  std::vector<std::uint32_t> numbers(roots.size(), kNone);  // For each root.
  std::vector<std::uint32_t> olds(vertex_count);
  std::iota(olds.begin(), olds.end(), 0U);
  for (std::uint32_t corner = 0; corner < roots.size(); ++corner) {
    std::uint32_t& vertex = triangles[corner / 3][corner % 3];
    const std::uint32_t root = root_of(corner);
    if (numbers[root] == kNone) {
      if (first_roots[vertex] == kNone) {
        first_roots[vertex] = root;
        numbers[root] = vertex;
      } else {
        numbers[root] = static_cast<std::uint32_t>(olds.size());
        olds.push_back(vertex);
      }
    }
    vertex = numbers[root];
  }
  return olds;
}

MeshPtr ToMesh(std::vector<Vec3f> vertices, std::vector<Triangle> triangles) {
  auto made = Mesh::Create(std::move(vertices), std::move(triangles));
  return std::holds_alternative<MeshPtr>(made) ? std::get<MeshPtr>(std::move(made)) : nullptr;
}

// Without vertices that no triangle has.
MeshPtr ToCompactMesh(std::span<const Vec3f> vertices, std::vector<Triangle> triangles) {
  std::vector<std::uint32_t> numbers(vertices.size(), kNone);
  std::vector<Vec3f> used;
  for (Triangle& triangle : triangles) {
    for (std::uint32_t& corner : triangle) {
      if (numbers[corner] == kNone) {
        numbers[corner] = static_cast<std::uint32_t>(used.size());
        used.push_back(vertices[corner]);
      }
      corner = numbers[corner];
    }
  }
  return ToMesh(std::move(used), std::move(triangles));
}

MeshPtr TurnedOver(const Mesh& mesh) {
  std::vector<Triangle> triangles(mesh.triangles().begin(), mesh.triangles().end());
  for (Triangle& t : triangles) {
    std::swap(t[1], t[2]);
  }
  return ToMesh({mesh.vertices().begin(), mesh.vertices().end()}, std::move(triangles));
}

class Maker {
 public:
  Maker(const Mesh& solid, const Matrix4& to_world, double distance_mm, MemoryBudget& memory,
        SolidProgress& progress, bool is_traced)
      : solid_(solid),
        to_world_(to_world),
        distance_(distance_mm),
        memory_(memory),
        progress_(progress),
        is_traced_(is_traced) {}

  std::variant<OffsetSurface, OffsetError> Run() {
    const std::optional<double> volume = SolidVolume(solid_);
    const std::optional<Matrix4> back = to_world_.Inverse();
    if (!volume || *volume == 0 || !back) {
      return OffsetError::kNotSolid;
    }
    is_inside_out_ = *volume < 0;
    Report(0.1);
    triangles_.assign(solid_.triangles().begin(), solid_.triangles().end());
    if (std::ranges::any_of(triangles_, [](const Triangle& t) {
          return t[0] == t[1] || t[1] == t[2] || t[2] == t[0];
        })) {
      return OffsetError::kNotSolid;
    }
    const std::vector<std::uint32_t> olds =
        SplitWhereTouching(triangles_, solid_.vertices().size(), memory_);
    places_.reserve(olds.size());
    for (const std::uint32_t old : olds) {
      places_.push_back(to_world_.TransformPoint(ToDouble(solid_.vertices()[old])));
    }
    FindFaces();
    Report(0.2);
    OffsetSurface result;
    const std::vector<Vec3d> moves = MovesOfCorners(result.most_off_mm);
    moved_places_.resize(places_.size());
    for (std::size_t i = 0; i < places_.size(); ++i) {
      moved_places_[i] = places_[i] + moves[i] * distance_;
    }
    moved_ = triangles_;
    if (HasTurned()) {
      FillFlatFacesAgain();
    }
    std::vector<Vec3f> vertices(places_.size());
    std::ranges::transform(moved_places_, vertices.begin(), [&](const Vec3d& place) {
      return ToFloat(back->TransformPoint(place));
    });
    const MeshPtr moved = ToMesh(std::move(vertices), moved_);
    if (!moved) {
      return OffsetError::kFailed;
    }
    Report(0.3);
    std::optional<OffsetError> error = KeepWhatIsRight(moved, result);
    // What was kept may be wrong where too much came together.
    const bool is_wrong =
        error ? *error == OffsetError::kTangled
              : result.short_area_mm2 > std::max(kLittle, AreaOf(*result.mesh) * kLittlePart);
    if (is_wrong && triangles_.size() <= kMostToSweep && CanSweep()) {
      error = MakeBySweeping(*back, result);
    }
    if (error) {
      return *error;
    }
    return result;
  }

 private:
  void Report(double fraction) {
    progress_.SetFraction(fraction);
    if (progress_.is_canceled()) {
      throw Canceled();
    }
  }

  void FindFaces() {
    // Normals in the world turn around if the transform mirrors.
    const Vec3d x = to_world_.TransformVector({1, 0, 0});
    const Vec3d y = to_world_.TransformVector({0, 1, 0});
    const Vec3d z = to_world_.TransformVector({0, 0, 1});
    sign_ = (Dot(Cross(x, y), z) < 0) != is_inside_out_ ? -1 : 1;
    // What single numbers of a file round.
    double size = 0;
    for (const Vec3d& place : places_) {
      size = std::max({size, std::abs(place.x), std::abs(place.y), std::abs(place.z)});
    }
    rounding_ = size * 2e-6;
    const double rounding = rounding_ / 2;
    faces_.resize(triangles_.size());
    for (std::size_t i = 0; i < faces_.size(); ++i) {
      const auto [a, b, c] = CornersOf(triangles_[i]);
      const Vec3d normal = Cross(b - a, c - a);
      const double twice = Length(normal);
      const double longest = std::max({Length(b - a), Length(c - b), Length(a - c)});
      if (twice > 0) {
        const double height = twice / longest;
        faces_[i] = {normal * (sign_ / twice),
                     height * height / (height * height + rounding * rounding)};
      }
    }
  }

  std::array<Vec3d, 3> CornersOf(const Triangle& t) const {
    return {places_[t[0]], places_[t[1]], places_[t[2]]};
  }

  // For a distance of 1.
  std::vector<Vec3d> MovesOfCorners(double& most_off_mm) const {
    std::vector<CornerMove> corners(places_.size());
    for (std::size_t i = 0; i < faces_.size(); ++i) {
      const std::array<Vec3d, 3> places = CornersOf(triangles_[i]);
      for (std::size_t k = 0; k < 3; ++k) {
        const Vec3d& here = places.at(k);
        const double angle =
            AngleBetween(places.at((k + 1) % 3) - here, places.at((k + 2) % 3) - here);
        corners[triangles_[i][k]].Add(faces_[i].normal, angle * faces_[i].weight);
      }
    }
    std::vector<Vec3d> result(places_.size());
    std::ranges::transform(corners, result.begin(), &CornerMove::Solve);
    double most = 0;
    for (std::size_t i = 0; i < faces_.size(); ++i) {
      constexpr double kSure = 0.5;
      if (faces_[i].weight > kSure) {
        for (const std::uint32_t corner : triangles_[i]) {
          most = std::max(most, std::abs(Dot(faces_[i].normal, result[corner]) - 1));
        }
      }
    }
    most_off_mm = most * std::abs(distance_);
    return result;
  }

  // Whether the triangle was turned over by moving its corners.
  bool IsTurned(std::size_t i) const {
    constexpr double kSure = 0.5;
    const Triangle& t = triangles_[i];
    const Vec3d& a = moved_places_[t[0]];
    return faces_[i].weight > kSure &&
           Dot(Cross(moved_places_[t[1]] - a, moved_places_[t[2]] - a), faces_[i].normal) * sign_ <
               0;
  }

  bool HasTurned() const {
    for (std::size_t i = 0; i < triangles_.size(); ++i) {
      if (IsTurned(i)) {
        return true;
      }
    }
    return false;
  }

  // In a flat face, triangles can turn over although its outline is right, such as beside a hole
  // that gets much smaller. Then it gets other triangles.
  void FillFlatFacesAgain() {
    const auto across = SideTable(triangles_, places_.size(), memory_).Across(memory_);
    if (std::ranges::any_of(across, [](Side side) { return side >= kManySides; })) {
      return;
    }
    std::vector<Vec3d> normals(faces_.size());
    std::ranges::transform(faces_, normals.begin(), &Face::normal);
    const FlatFaces flat = FindFlatFaces(places_, triangles_, normals, across, rounding_);
    SpreadAlongEdges(flat, triangles_, across, places_, moved_places_);
    std::vector<Triangle> triangles;
    std::vector<TriangleSource> sources;
    for (std::uint32_t face = 0; face < flat.members.size(); ++face) {
      const std::vector<std::uint32_t>& members = flat.members[face];
      std::vector<Triangle> filled;
      if (members.size() > 1 &&
          std::ranges::any_of(members, [this](std::uint32_t i) { return IsTurned(i); })) {
        filled = FillFlatFace(flat, face, triangles_, across, moved_places_,
                              normals[flat.largest[face]] * sign_);
      }
      if (filled.empty()) {
        for (const std::uint32_t i : members) {
          triangles.push_back(triangles_[i]);
          sources.push_back({i, false});
        }
        continue;
      }
      std::vector<Triangle> olds;
      olds.reserve(members.size());
      for (const std::uint32_t i : members) {
        olds.push_back(triangles_[i]);
      }
      const SurfaceFinder finder(OldPlaces(), olds);
      for (const Triangle& t : filled) {
        const Vec3d middle = (places_[t[0]] + places_[t[1]] + places_[t[2]]) * (1.0 / 3);
        triangles.push_back(t);
        sources.push_back({members[finder.NearestTo(middle).facet], true});
      }
    }
    moved_ = std::move(triangles);
    moved_sources_ = std::move(sources);
  }

  std::vector<Vec3f> OldPlaces() const {
    std::vector<Vec3f> result(places_.size());
    std::ranges::transform(places_, result.begin(), ToFloat);
    return result;
  }

  double AreaOf(const Mesh& mesh) const {
    double twice = 0;
    for (const Triangle& t : mesh.triangles()) {
      const auto place = [&](std::size_t k) {
        return to_world_.TransformPoint(ToDouble(mesh.vertices()[t[k]]));
      };
      const Vec3d a = place(0);
      twice += Length(Cross(place(1) - a, place(2) - a));
    }
    return twice / 2;
  }

  // Sets the result to what is left of `moved` without places where it turned over or went into
  // itself.
  std::optional<OffsetError> KeepWhatIsRight(const MeshPtr& moved, OffsetSurface& result) {
    std::vector<std::uint32_t> all(moved_.size());
    std::iota(all.begin(), all.end(), 0U);
    const auto kept = KeepOutside(*moved, all, is_inside_out_, memory_, [this] { Report(0.5); });
    Report(0.7);
    if (!kept) {
      return OffsetError::kTangled;
    }
    if (kept->triangles.empty()) {
      return OffsetError::kNothingLeft;
    }
    const bool is_same = kept->triangles.size() == moved_.size() &&
                         std::ranges::none_of(kept->sources, &TriangleSource::is_changed);
    if (is_same && !HasTurned()) {
      result.mesh = moved;
      return std::nullopt;
    }
    std::vector<Vec3f> vertices(moved->vertices().begin(), moved->vertices().end());
    vertices.insert(vertices.end(), kept->new_vertices.begin(), kept->new_vertices.end());
    std::vector<Triangle> triangles(kept->triangles.begin(), kept->triangles.end());
    result.sources.assign(kept->sources.begin(), kept->sources.end());
    if (!moved_sources_.empty()) {
      for (TriangleSource& source : result.sources) {
        if (source.triangle != TriangleSource::kNew) {
          const TriangleSource& before = moved_sources_[source.triangle];
          source = {before.triangle, source.is_changed || before.is_changed};
        }
      }
    }
    DropWhatIsTooNear(vertices, triangles, result);
    if (triangles.empty()) {
      return OffsetError::kNothingLeft;
    }
    result.mesh = ToCompactMesh(vertices, std::move(triangles));
    const std::optional<double> volume = result.mesh ? SolidVolume(*result.mesh) : std::nullopt;
    Report(0.95);
    if (!volume || (*volume < 0) != is_inside_out_) {
      return OffsetError::kTangled;
    }
    return std::nullopt;
  }

  bool CanSweep() const {
    return std::ranges::all_of(faces_, [](const Face& face) { return Length(face.normal) > 0; });
  }

  std::optional<OffsetError> MakeBySweeping(const Matrix4& back, OffsetSurface& result) {
    std::vector<Triangle> triangles = triangles_;
    std::vector<Vec3d> normals(faces_.size());
    std::ranges::transform(faces_, normals.begin(), &Face::normal);
    if (sign_ < 0) {
      for (Triangle& t : triangles) {
        std::swap(t[1], t[2]);
      }
    }
    const auto across = SideTable(triangles, places_.size(), memory_).Across(memory_);
    if (std::ranges::any_of(across, [](Side side) { return side >= kManySides; })) {
      return OffsetError::kTangled;
    }
    auto run = MakeSweptSolid({.places = places_,
                               .triangles = triangles,
                               .normals = normals,
                               .across = across,
                               .distance_mm = distance_,
                               .to_result = back,
                               .is_traced = is_traced_},
                              progress_);
    if (const auto* error = std::get_if<SolidError>(&run)) {
      return error->kind == SolidError::Kind::kCanceled ? OffsetError::kCanceled
                                                        : OffsetError::kFailed;
    }
    auto& swept = std::get<SweptSolid>(run);
    if (!swept.mesh) {
      return OffsetError::kNothingLeft;
    }
    result.mesh = is_inside_out_ ? TurnedOver(*swept.mesh) : std::move(swept.mesh);
    result.short_area_mm2 = 0;
    result.sources.assign(result.mesh->triangles().size(), {});
    for (std::size_t i = 0; i < swept.sources.size(); ++i) {
      result.sources[i] = {swept.sources[i], true};
    }
    return std::nullopt;
  }

  // Something that is thin in two directions turns over twice, and then looks right again. It is
  // too near to the old surface. Whole shells of that go. What is joined to others stays, and is
  // counted.
  void DropWhatIsTooNear(std::span<const Vec3f> vertices, std::vector<Triangle>& triangles,
                         OffsetSurface& result) {
    const SurfaceFinder old_surface(OldPlaces(), triangles_);
    constexpr double kEnough = 0.95;
    const double least = std::abs(distance_) * kEnough - result.most_off_mm;
    std::vector<double> areas(triangles.size());
    std::vector<std::uint8_t> is_near(triangles.size());
    ForEachInParallel(
        triangles.size(),
        [&](std::size_t i) {
          const auto place = [&](std::size_t k) {
            return to_world_.TransformPoint(ToDouble(vertices[triangles[i][k]]));
          };
          const Vec3d a = place(0);
          const Vec3d b = place(1);
          const Vec3d c = place(2);
          areas[i] = Length(Cross(b - a, c - a)) / 2;
          const Vec3d middle = (a + b + c) * (1.0 / 3);
          is_near[i] = old_surface.NearestTo(middle, std::abs(distance_)).distance < least ? 1 : 0;
        },
        [this](double part) { Report(0.7 + part * 0.2); });
    const auto across = SideTable(triangles, vertices.size(), memory_).Across(memory_);
    const Shells shells = FindShells(vertices, triangles, across, memory_, [this] { Report(0.9); });
    std::vector<double> near_areas(shells.shells.size());
    std::vector<double> whole_areas(shells.shells.size());
    for (std::size_t i = 0; i < triangles.size(); ++i) {
      whole_areas[shells.numbers[i]] += areas[i];
      near_areas[shells.numbers[i]] += is_near[i] != 0 ? areas[i] : 0;
    }
    const auto is_dropped = [&](std::size_t shell) {
      return near_areas[shell] > whole_areas[shell] / 2;
    };
    std::size_t next = 0;
    for (std::size_t i = 0; i < triangles.size(); ++i) {
      if (!is_dropped(shells.numbers[i])) {
        triangles[next] = triangles[i];
        result.sources[next++] = result.sources[i];
      }
    }
    triangles.resize(next);
    result.sources.resize(next);
    for (std::size_t shell = 0; shell < near_areas.size(); ++shell) {
      result.short_area_mm2 += is_dropped(shell) ? 0 : near_areas[shell];
    }
  }

  const Mesh& solid_;
  const Matrix4& to_world_;
  double distance_;
  MemoryBudget& memory_;
  SolidProgress& progress_;
  bool is_traced_;
  bool is_inside_out_ = false;
  double sign_ = 1;
  double rounding_ = 0;  // How far a place may be off a plane that it belongs to.
  std::vector<Triangle> triangles_;
  std::vector<Vec3d> places_;  // In the world.
  std::vector<Face> faces_;
  std::vector<Vec3d> moved_places_;
  // Between these. Where they come from is empty if they are the old ones.
  std::vector<Triangle> moved_;
  std::vector<TriangleSource> moved_sources_;
};

}  // namespace

std::variant<OffsetSurface, OffsetError> MakeOffsetSurface(const Mesh& solid,
                                                           const Matrix4& to_world,
                                                           double distance_mm, MemoryBudget& memory,
                                                           SolidProgress& progress,
                                                           bool is_traced) {
  try {
    return Maker(solid, to_world, distance_mm, memory, progress, is_traced).Run();
  } catch (const Canceled&) {
    return OffsetError::kCanceled;
  } catch (const std::bad_alloc&) {
    throw;
  } catch (const std::exception&) {
    return OffsetError::kFailed;
  }
}

}  // namespace mulciber
