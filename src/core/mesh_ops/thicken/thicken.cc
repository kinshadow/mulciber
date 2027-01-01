#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/crossings.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/open_shells.h"
#include "core/geometry/outer_surface.h"
#include "core/geometry/parallel.h"
#include "core/geometry/shells.h"
#include "core/geometry/sides.h"
#include "core/geometry/surface_finder.h"
#include "core/mesh_ops/api/mesh_operation.h"
#include "core/mesh_ops/thicken/back_side.h"

namespace mulciber {
namespace {

constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();

[[noreturn]] void Fail(std::vector<std::uint32_t> where) {
  std::ranges::sort(where);
  where.erase(std::ranges::unique(where).begin(), where.end());
  throw OperationFailure(OperationError::Kind::kFailed, std::move(where));
}

struct Request {
  double thickness_mm = 2;
  bool other_side = false;
  bool may_cut = false;      // The old surface, where there is no room.
  std::optional<Vec3d> way;  // In millimeters, with length 1.
  Vec3d size;                // How many millimeters one unit along each axis is.
};

class Thickener {
 public:
  Thickener(const Mesh& mesh, const Request& request, OperationContext& context)
      : mesh_(mesh), request_(request), context_(context) {}

  OperationResult Run(const MeshSelection& selection) {
    if (!FindFronts(selection)) {
      return {};
    }
    NumberCorners();
    LookAtFronts();
    context_.ReportProgress(0.05);
    const MemoryClaim claim(context_.memory(),
                            SurfaceFinder::EstimateBytes(mesh_.triangles().size()));
    const SurfaceFinder all(places_, mesh_.triangles());
    std::vector<std::uint8_t> is_turned(mesh_.triangles().size());
    for (std::uint32_t i = 0; i < front_count(); ++i) {
      const std::uint32_t triangle = open_.triangles[i];
      is_turned[triangle] = open_.corners[i] != mesh_.triangles()[triangle] ? 1 : 0;
    }
    BackSide back(corner_places_, corner_triangles_, all, is_turned, [this] { context_.Check(); });
    back.Place(request_.thickness_mm, request_.way,
               [this](double part) { context_.ReportProgress(0.05 + 0.45 * part); });

    // What crosses in the end gets less thickness, until it doesn't, or that no longer helps.
    constexpr int kMostRounds = 16;
    constexpr int kPatience = 4;
    std::size_t least = std::numeric_limits<std::size_t>::max();
    int improved_at = 0;
    std::vector<Vec3d> best;
    for (int round = 0; round < kMostRounds; ++round) {
      context_.ReportProgress(0.5 + 0.4 * round / kMostRounds);
      Solid solid = Assemble(back.ways());
      const std::vector<std::uint32_t> trouble = Resolve(solid, back.ways(), round);
      if (trouble.empty()) {
        return Result(solid);
      }
      constexpr double kClearly = 0.95;
      if (static_cast<double>(trouble.size()) < kClearly * static_cast<double>(least)) {
        least = trouble.size();
        improved_at = round;
        best.assign(back.ways().begin(), back.ways().end());
      }
      if (round == kMostRounds - 1 || round - improved_at >= kPatience) {
        if (request_.may_cut) {
          back.set_ways(std::move(best));
          if (const std::optional<Solid> cut = CutUntilClear(back)) {
            return Result(*cut);
          }
        }
        Fail(MeshNumbers(trouble));
      }
      constexpr double kShare = 0.7;
      back.DrawBack(CornersOf(trouble), kShare);
    }
    return {};
  }

 private:
  // What the new surface is made of. First the fronts, which are the old triangles, then a back
  // for each, and then the sides.
  struct Solid {
    std::vector<Vec3f> vertices;
    std::vector<Triangle> triangles;
    std::vector<std::uint32_t> origins;  // For each triangle, its number when there were no cuts.
    std::vector<std::uint8_t> is_cut;
  };

  std::uint32_t front_count() const { return static_cast<std::uint32_t>(open_.triangles.size()); }

  Vec3d PlaceOf(std::uint32_t vertex) const {
    const Vec3d p = ToDouble(mesh_.vertices()[vertex]);
    return {p.x * request_.size.x, p.y * request_.size.y, p.z * request_.size.z};
  }

  std::vector<std::uint32_t> MeshNumbers(std::vector<std::uint32_t> fronts) const {
    for (std::uint32_t& front : fronts) {
      front = open_.triangles[front];
    }
    return fronts;
  }

  // False if there is nothing to do.
  bool FindFronts(const MeshSelection& selection) {
    MemoryBudget& memory = context_.memory();
    const std::size_t vertex_count = mesh_.vertices().size();
    const BudgetVector<Side> across =
        SideTable(mesh_.triangles(), vertex_count, memory).Across(memory);
    open_ = FindOpenShells(mesh_, across, selection.triangles, request_.size, memory,
                           [this] { context_.Check(); });
    if (open_.triangles.empty()) {
      return false;
    }
    if (!open_.one_sided.empty()) {
      Fail(open_.one_sided);
    }
    fronts_.assign(mesh_.triangles().size(), kNone);
    for (std::uint32_t i = 0; i < front_count(); ++i) {
      fronts_[open_.triangles[i]] = i;
    }
    for (std::uint32_t i = 0; i < fronts_.size(); ++i) {
      if (fronts_[i] == kNone) {
        rest_.push_back(i);
      }
    }
    places_.reserve(vertex_count);
    for (std::uint32_t i = 0; i < vertex_count; ++i) {
      places_.push_back(ToFloat(PlaceOf(i)));
    }
    if (request_.way) {
      FaceAwayFrom(*request_.way);
    } else if (request_.other_side) {
      TurnAll();
    }
    // Sides of the fronts that have nothing beside them.
    for (std::uint32_t i = 0; i < front_count(); ++i) {
      const Triangle& old = mesh_.triangles()[open_.triangles[i]];
      const Triangle& own = open_.corners[i];
      for (std::uint32_t k = 0; k < 3; ++k) {
        if (across[open_.triangles[i] * 3 + k] < kManySides) {
          continue;
        }
        // The same side may have another place in the triangle if that is turned.
        for (std::uint32_t j = 0; j < 3; ++j) {
          const std::uint32_t from = own.at(j);
          const std::uint32_t to = own.at((j + 1) % 3);
          if (std::minmax(from, to) == std::minmax(old.at(k), old.at((k + 1) % 3))) {
            borders_.push_back(i * 3 + j);
          }
        }
      }
    }
    across_.assign(across.begin(), across.end());
    return true;
  }

  void TurnAll() {
    for (Triangle& t : open_.corners) {
      std::swap(t[1], t[2]);
    }
  }

  // Something can only get thicker in a direction that its surface doesn't run along.
  void FaceAwayFrom(const Vec3d& way) {
    std::vector<double> slopes;
    std::vector<double> sizes;
    slopes.reserve(open_.corners.size());
    sizes.reserve(open_.corners.size());
    double sum = 0;
    for (const Triangle& t : open_.corners) {
      const Vec3d a = ToDouble(places_[t[0]]);
      const Vec3d area = Cross(ToDouble(places_[t[1]]) - a, ToDouble(places_[t[2]]) - a);
      sum += Dot(area, way);
      slopes.push_back(Dot(area, way));
      sizes.push_back(Length(area));
    }
    if (sum > 0) {
      TurnAll();
    }
    std::vector<std::uint32_t> where;
    for (std::uint32_t i = 0; i < slopes.size(); ++i) {
      constexpr double kLeastSlope = 0.02;
      const double slope = sum > 0 ? -slopes[i] : slopes[i];
      if (sizes[i] > 0 && slope > -kLeastSlope * sizes[i]) {
        where.push_back(open_.triangles[i]);
      }
    }
    if (!where.empty()) {
      Fail(std::move(where));
    }
  }

  // Where two parts of a surface only touch at a corner, each needs its own behind it.
  void NumberCorners() {
    const std::size_t count = std::size_t{front_count()} * 3;
    std::vector<std::uint32_t> roots(count);
    std::iota(roots.begin(), roots.end(), 0U);
    const auto root_of = [&roots](std::uint32_t corner) {
      while (roots[corner] != corner) {
        roots[corner] = roots[roots[corner]];
        corner = roots[corner];
      }
      return corner;
    };
    for (std::uint32_t i = 0; i < front_count(); ++i) {
      const std::uint32_t triangle = open_.triangles[i];
      const Triangle& old = mesh_.triangles()[triangle];
      for (std::uint32_t k = 0; k < 3; ++k) {
        const Side other = across_[triangle * 3 + k];
        if (other >= kManySides) {
          continue;
        }
        const std::uint32_t beside = fronts_[other / 3];
        for (const std::uint32_t vertex : {old.at(k), old.at((k + 1) % 3)}) {
          const auto place_in = [vertex](const Triangle& t) {
            return t[0] == vertex ? 0U : t[1] == vertex ? 1U : 2U;
          };
          roots[root_of(i * 3 + place_in(open_.corners[i]))] =
              root_of(beside * 3 + place_in(open_.corners[beside]));
        }
      }
    }
    std::vector<std::uint32_t> numbers(count, kNone);
    corner_triangles_.reserve(front_count());
    for (std::uint32_t i = 0; i < front_count(); ++i) {
      Triangle t{};
      for (std::uint32_t k = 0; k < 3; ++k) {
        std::uint32_t& number = numbers[root_of(i * 3 + k)];
        if (number == kNone) {
          number = static_cast<std::uint32_t>(corner_places_.size());
          corner_places_.push_back(ToDouble(places_[open_.corners[i].at(k)]));
          corner_vertices_.push_back(mesh_.vertices()[open_.corners[i].at(k)]);
        }
        t.at(k) = number;
      }
      corner_triangles_.push_back(t);
    }
  }

  // The triangle of the front that one of the new ones belongs to.
  std::uint32_t FrontOf(std::uint32_t origin) const {
    if (origin < 2 * front_count()) {
      return origin % front_count();
    }
    return borders_[(origin - 2 * front_count()) / 2] / 3;
  }

  Solid Assemble(std::span<const Vec3d> ways) const {
    Solid solid;
    const auto count = static_cast<std::uint32_t>(ways.size());
    solid.vertices = corner_vertices_;
    solid.vertices.reserve(2 * ways.size());
    for (std::size_t i = 0; i < ways.size(); ++i) {
      const Vec3d way = {ways[i].x / request_.size.x, ways[i].y / request_.size.y,
                         ways[i].z / request_.size.z};
      solid.vertices.push_back(ToFloat(ToDouble(corner_vertices_[i]) + way));
    }
    solid.triangles = corner_triangles_;
    solid.triangles.reserve(2 * (corner_triangles_.size() + borders_.size()));
    for (const Triangle& t : corner_triangles_) {
      solid.triangles.push_back({count + t[0], count + t[2], count + t[1]});
    }
    for (const Side side : borders_) {
      const Triangle& t = corner_triangles_[side / 3];
      const std::uint32_t a = t.at(side % 3);
      const std::uint32_t b = t.at((side + 1) % 3);
      solid.triangles.push_back({b, a, count + a});
      solid.triangles.push_back({b, count + a, count + b});
    }
    solid.origins.resize(solid.triangles.size());
    std::iota(solid.origins.begin(), solid.origins.end(), 0U);
    solid.is_cut.resize(solid.triangles.size());
    return solid;
  }

  // More than these are sorted out elsewhere, by giving them less thickness.
  static constexpr std::size_t kMostCrossings = 2'000'000;

  // The crossings between these, and with what isn't thickened. That has the numbers after them, in
  // the order of rest_.
  std::vector<std::array<std::uint32_t, 2>> CrossingsOf(const Solid& solid) const {
    std::vector<Vec3f> vertices;
    vertices.reserve(solid.vertices.size() + 3 * rest_.size());
    vertices = solid.vertices;
    std::vector<Triangle> triangles;
    triangles.reserve(solid.triangles.size() + rest_.size());
    triangles = solid.triangles;
    for (const std::uint32_t triangle : rest_) {
      const auto first = static_cast<std::uint32_t>(vertices.size());
      for (const std::uint32_t corner : mesh_.triangles()[triangle]) {
        vertices.push_back(mesh_.vertices()[corner]);
      }
      triangles.push_back({first, first + 1, first + 2});
    }
    const MemoryClaim claim(context_.memory(), BoxTree::EstimateBytes(triangles.size()));
    const Mesh::CreateResult mesh = Mesh::Create(std::move(vertices), std::move(triangles));
    if (!std::holds_alternative<MeshPtr>(mesh)) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    CrossingOptions options;
    options.max_lines = kMostCrossings;
    options.should_stop = [this] { return context_.is_canceled(); };
    std::optional<Crossings> crossings = FindCrossings(*std::get<MeshPtr>(mesh), options);
    context_.Check();
    if (!crossings) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    return std::move(crossings->triangles);
  }

  // Where the surface crosses itself already, it is cut with the rest. Other shells that cross it
  // go on doing so.
  void LookAtFronts() {
    was_crossing_.assign(front_count(), 0);
    // Surfaces that share an edge may pass through each other there.
    for (std::uint32_t i = 0; i < front_count(); ++i) {
      for (std::uint32_t k = 0; k < 3; ++k) {
        if (across_[open_.triangles[i] * 3 + k] == kManySides) {
          was_crossing_[i] = 1;
        }
      }
    }
    Solid fronts;
    fronts.vertices = corner_vertices_;
    fronts.triangles = corner_triangles_;
    for (const auto& [a, b] : CrossingsOf(fronts)) {
      const bool is_a_front = a < front_count();
      const bool is_b_front = b < front_count();
      if (is_a_front && is_b_front) {
        was_crossing_[a] = 1;
        was_crossing_[b] = 1;
      } else if (is_a_front || is_b_front) {
        ignored_.insert(ShellOfRest(is_a_front ? b : a, front_count()));
      }
    }
  }

  // Of the other shells, by its number in what CrossingsOf() gives.
  std::uint32_t ShellOfRest(std::uint32_t number, std::size_t count) const {
    return open_.shells[rest_[number - count]];
  }

  struct Found {
    // Of everything new that crosses itself: the two triangles, by their numbers without cuts.
    std::vector<std::array<std::uint32_t, 2>> pairs;
    std::vector<std::uint32_t> at_rest;  // Fronts of what is new and crosses something that stays.
    std::set<std::uint32_t> shells;      // What they cross.
  };

  // After a cut, crossings that the old surface had may be left where it was rounded. They stay.
  Found Look(const Solid& solid, bool is_after_cut) const {
    Found found;
    const std::size_t count = solid.triangles.size();
    for (const auto& [a, b] : CrossingsOf(solid)) {
      const bool is_a_new = a < count;
      const bool is_b_new = b < count;
      if (is_a_new && is_b_new) {
        if (is_after_cut && solid.origins[a] < front_count() && solid.origins[b] < front_count()) {
          continue;
        }
        found.pairs.push_back({solid.origins[a], solid.origins[b]});
      } else if (is_a_new || is_b_new) {
        if (const std::uint32_t shell = ShellOfRest(is_a_new ? b : a, count);
            !ignored_.contains(shell)) {
          found.at_rest.push_back(FrontOf(solid.origins[is_a_new ? a : b]));
          found.shells.insert(shell);
        }
      }
    }
    return found;
  }

  // Cuts away what overlaps. Returns the fronts where that isn't enough, and nothing if all is
  // well.
  std::vector<std::uint32_t> Resolve(Solid& solid, std::span<const Vec3d> ways, int round) {
    for (const bool is_cut : {false, true}) {
      const Found found = Look(solid, is_cut);
      if (!found.at_rest.empty()) {
        // Something else may be right behind the surface, where there is no room for anything.
        constexpr int kEnoughRounds = 3;
        if (round >= kEnoughRounds) {
          ignored_.insert(found.shells.begin(), found.shells.end());
        } else {
          return found.at_rest;
        }
      }
      if (found.pairs.empty()) {
        return {};
      }
      // What is rounded may cross again in a few places. Another cut there only makes more of them,
      // but from other corners it comes out in another way.
      if (is_cut || found.pairs.size() >= kMostCrossings || !Cut(solid)) {
        return FrontsOf(found.pairs, {});
      }
      if (const std::vector<std::uint8_t> is_lost = LostFronts(solid); !is_lost.empty()) {
        std::vector<std::uint32_t> result = CoveringFronts(Assemble(ways), is_lost);
        for (const std::uint32_t front : FrontsOf(found.pairs, is_lost)) {
          result.push_back(front);
        }
        return result;
      }
    }
    return {};
  }

  // Cuts away what overlaps, whatever that does to the old surface. Nothing if it can't be done.
  std::optional<Solid> CutUntilClear(BackSide& back) const {
    constexpr int kMostRounds = 12;
    for (int round = 0; round < kMostRounds; ++round) {
      Solid solid = Assemble(back.ways());
      if (!Cut(solid)) {
        return std::nullopt;
      }
      const Found found = Look(solid, true);
      if (found.pairs.empty()) {
        return solid;
      }
      constexpr double kShare = 0.9;
      back.DrawBack(CornersOf(FrontsOf(found.pairs, {})), kShare);
    }
    return std::nullopt;
  }

  std::vector<std::uint8_t> CornersOf(std::span<const std::uint32_t> fronts) const {
    std::vector<std::uint8_t> is_one(corner_places_.size());
    for (const std::uint32_t front : fronts) {
      for (const std::uint32_t corner : corner_triangles_[front]) {
        is_one[corner] = 1;
      }
    }
    return is_one;
  }

  // Those whose back goes past a lost triangle. It may be inside of that without crossing anything.
  std::vector<std::uint32_t> CoveringFronts(const Solid& solid,
                                            std::span<const std::uint8_t> is_lost) const {
    const MemoryClaim claim(context_.memory(),
                            SurfaceFinder::EstimateBytes(solid.triangles.size()));
    const SurfaceFinder finder(solid.vertices, solid.triangles);
    std::vector<std::uint32_t> covering(front_count(), kNone);
    const double reach = Length(mesh_.bounds().maximum - mesh_.bounds().minimum);
    ForEachInParallel(
        covering.size(),
        [&](std::size_t i) {
          if (is_lost[i] == 0) {
            return;
          }
          const Facet& facet = finder.facets()[i];
          const Vec3d normal = Cross(facet[1] - facet[0], facet[2] - facet[0]);
          if (Length(normal) > 0) {
            const Vec3d middle = (facet[0] + facet[1] + facet[2]) * (1.0 / 3);
            const Meeting out = FirstAlong(finder, middle, Normalized(normal), reach);
            covering[i] = out.facet ? FrontOf(*out.facet) : kNone;
          }
        },
        [this](double /*part*/) { context_.Check(); });
    std::erase(covering, kNone);
    return covering;
  }

  // Those with something new that crosses, or only with what has come out through a lost one.
  std::vector<std::uint32_t> FrontsOf(std::span<const std::array<std::uint32_t, 2>> pairs,
                                      std::span<const std::uint8_t> is_lost) const {
    std::vector<std::uint32_t> result;
    const auto take = [&](const auto& counts) {
      for (const auto& [a, b] : pairs) {
        if (counts(a) || counts(b)) {
          result.push_back(FrontOf(a));
          result.push_back(FrontOf(b));
        }
      }
    };
    if (!is_lost.empty()) {
      take([&](std::uint32_t origin) { return origin < front_count() && is_lost[origin] != 0; });
    }
    if (result.empty()) {
      take([](std::uint32_t /*origin*/) { return true; });
    }
    return result;
  }

  bool Cut(Solid& solid) const {
    std::vector<std::uint32_t> surface(solid.triangles.size());
    std::iota(surface.begin(), surface.end(), 0U);
    const Mesh::CreateResult mesh = Mesh::Create(solid.vertices, solid.triangles);
    if (!std::holds_alternative<MeshPtr>(mesh)) {
      return false;
    }
    const std::optional<OuterSurface> kept = KeepOutside(
        *std::get<MeshPtr>(mesh), surface, false, context_.memory(), [this] { context_.Check(); });
    if (!kept) {
      return false;
    }
    Solid next;
    next.vertices = std::move(solid.vertices);
    next.vertices.insert(next.vertices.end(), kept->new_vertices.begin(), kept->new_vertices.end());
    next.triangles.assign(kept->triangles.begin(), kept->triangles.end());
    next.origins.reserve(kept->sources.size());
    next.is_cut.reserve(kept->sources.size());
    for (const TriangleSource& source : kept->sources) {
      next.origins.push_back(solid.origins[source.triangle]);
      next.is_cut.push_back(source.is_changed ? 1 : solid.is_cut[source.triangle]);
    }
    solid = std::move(next);
    return true;
  }

  // Marks old triangles that are no longer there as they were.
  std::vector<std::uint8_t> ChangedFronts(const Solid& solid) const {
    std::vector<std::uint8_t> is_changed(front_count(), 1);
    for (std::size_t i = 0; i < solid.triangles.size(); ++i) {
      if (solid.origins[i] < front_count() && solid.is_cut[i] == 0) {
        is_changed[solid.origins[i]] = 0;
      }
    }
    return is_changed;
  }

  // The same without those around places where the old surface crossed itself. Empty if there are
  // none.
  std::vector<std::uint8_t> LostFronts(const Solid& solid) const {
    std::vector<std::uint8_t> is_lost = ChangedFronts(solid);
    std::vector<std::uint32_t> waiting;
    const auto take = [&](std::uint32_t front) {
      if (is_lost[front] != 0) {
        is_lost[front] = 0;
        waiting.push_back(front);
      }
    };
    for (std::uint32_t i = 0; i < front_count(); ++i) {
      if (was_crossing_[i] != 0) {
        take(i);
      }
    }
    while (!waiting.empty()) {
      const std::uint32_t triangle = open_.triangles[waiting.back()];
      waiting.pop_back();
      for (std::uint32_t k = 0; k < 3; ++k) {
        if (const Side other = across_[triangle * 3 + k]; other < kManySides) {
          take(fronts_[other / 3]);
        }
      }
    }
    if (std::ranges::find(is_lost, 1) == is_lost.end()) {
      return {};
    }
    return is_lost;
  }

  // For each front, whether it has clearly less behind it than it should.
  std::vector<std::uint8_t> FindThin(const Solid& solid) const {
    std::vector<Vec3f> places;
    places.reserve(solid.vertices.size());
    for (const Vec3f& vertex : solid.vertices) {
      const Vec3d p = ToDouble(vertex);
      places.push_back(
          ToFloat({p.x * request_.size.x, p.y * request_.size.y, p.z * request_.size.z}));
    }
    std::vector<Triangle> backs;
    for (std::size_t i = 0; i < solid.triangles.size(); ++i) {
      if (solid.origins[i] >= front_count() && solid.origins[i] < 2 * front_count()) {
        backs.push_back(solid.triangles[i]);
      }
    }
    std::vector<std::uint8_t> is_thin(front_count());
    if (backs.empty()) {
      return is_thin;
    }
    const MemoryClaim claim(context_.memory(), SurfaceFinder::EstimateBytes(backs.size()));
    const SurfaceFinder finder(places, backs);
    ForEachInParallel(
        is_thin.size(),
        [&](std::size_t i) {
          const Triangle& t = open_.corners[i];
          const Vec3d a = ToDouble(places_[t[0]]);
          const Vec3d b = ToDouble(places_[t[1]]);
          const Vec3d c = ToDouble(places_[t[2]]);
          const Vec3d normal = Cross(b - a, c - a);
          if (Length(normal) > 0) {
            constexpr double kEnough = 0.9;
            const Vec3d way = request_.way.value_or(Normalized(normal) * -1.0);
            const Vec3d middle = (a + b + c) * (1.0 / 3);
            is_thin[i] =
                FirstAlong(finder, middle, way * request_.thickness_mm, 1).distance < kEnough;
          }
        },
        [this](double /*part*/) { context_.Check(); });
    return is_thin;
  }

  OperationResult Result(const Solid& solid) const {
    context_.ReportProgress(0.9);
    const std::vector<std::uint8_t> is_thin = FindThin(solid);
    // The old ones first, in their old order. What was cut off them is beside them.
    std::vector<std::uint32_t> order(solid.triangles.size());
    std::iota(order.begin(), order.end(), 0U);
    std::ranges::stable_sort(order, {}, [&solid](std::uint32_t i) { return solid.origins[i]; });
    auto next = order.begin();
    std::vector<Triangle> triangles;
    std::vector<TriangleSource> sources;
    const std::size_t count = mesh_.triangles().size() - front_count() + order.size();
    triangles.reserve(count);
    sources.reserve(count);
    // What isn't thickened keeps its corners, after those of the solid.
    std::vector<Vec3f> vertices = solid.vertices;
    const auto first = static_cast<std::uint32_t>(vertices.size());
    vertices.insert(vertices.end(), mesh_.vertices().begin(), mesh_.vertices().end());
    MeshSelection selected;
    for (std::uint32_t i = 0; i < mesh_.triangles().size(); ++i) {
      const Triangle& old = mesh_.triangles()[i];
      const std::uint32_t front = fronts_[i];
      if (front == kNone) {
        triangles.push_back({first + old[0], first + old[1], first + old[2]});
        sources.push_back({i, false});
        continue;
      }
      for (; next != order.end() && solid.origins[*next] == front; ++next) {
        if (is_thin[front] != 0) {
          selected.triangles.push_back(static_cast<std::uint32_t>(triangles.size()));
        }
        const bool is_cut = solid.is_cut[*next] != 0;
        triangles.push_back(is_cut ? solid.triangles[*next] : corner_triangles_[front]);
        sources.push_back({i, is_cut || open_.corners[front] != old});
      }
    }
    for (; next != order.end(); ++next) {
      triangles.push_back(solid.triangles[*next]);
      sources.emplace_back();
    }
    std::set<std::uint32_t> shells;
    for (const std::uint32_t triangle : open_.triangles) {
      shells.insert(open_.shells[triangle]);
    }
    OperationResult result =
        MakeOperationResult(vertices, triangles, sources, shells.size(), context_, selected);
    result.short_of = static_cast<std::size_t>(std::ranges::count(is_thin, 1));
    const std::vector<std::uint8_t> is_changed = ChangedFronts(solid);
    result.cut_away = static_cast<std::size_t>(std::ranges::count(is_changed, 1));
    return result;
  }

  const Mesh& mesh_;
  Request request_;
  OperationContext& context_;
  OpenShells open_;
  std::vector<std::uint32_t> fronts_;       // For each triangle of the mesh, its number in open_.
  std::vector<std::uint32_t> rest_;         // Triangles that aren't thickened.
  std::vector<std::uint8_t> was_crossing_;  // Fronts that crossed another one before.
  std::set<std::uint32_t> ignored_;         // Other shells that crossed a front before.
  std::vector<Side> across_;
  std::vector<Vec3f> places_;  // Of the vertices, in millimeters.
  std::vector<Side> borders_;  // Of the triangles in open_.
  // The corners that get one behind them.
  std::vector<Vec3d> corner_places_;
  std::vector<Vec3f> corner_vertices_;      // The same in units of the mesh.
  std::vector<Triangle> corner_triangles_;  // For each in open_.
};

// Makes solids of surfaces that aren't closed, with a second side behind them.
class Thicken : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    constexpr double kMost = 1e9;
    constexpr double kSmallest = 1e-9;
    static const OperationInfo own_info{
        .id = "thicken",
        .version = 1,
        .name = "Thicken",
        .doing = "Giving thickness",
        .settings =
            {
                {.id = "thickness",
                 .name = "Thickness",
                 .initial = 2,
                 .minimum = 0.001,
                 .maximum = kMost,
                 .is_length = true},
                {.id = "other_side", .name = "To the other side", .is_switch = true},
                {.id = "may_cut", .name = "Cut the surface if there is no room", .is_switch = true},
                // All 0 for straight behind the surface.
                {.id = "way_x", .name = "X", .minimum = -kMost, .maximum = kMost},
                {.id = "way_y", .name = "Y", .minimum = -kMost, .maximum = kMost},
                {.id = "way_z", .name = "Z", .minimum = -kMost, .maximum = kMost},
                {.id = "mm_x",
                 .name = "Size of X",
                 .initial = 1,
                 .minimum = kSmallest,
                 .maximum = kMost},
                {.id = "mm_y",
                 .name = "Size of Y",
                 .initial = 1,
                 .minimum = kSmallest,
                 .maximum = kMost},
                {.id = "mm_z",
                 .name = "Size of Z",
                 .initial = 1,
                 .minimum = kSmallest,
                 .maximum = kMost},
            },
        .needs_joined = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    const std::uint64_t once =
        OwnBytes(mesh) + SideTable::EstimateBytes(triangles, vertices) +
        EstimateShellsBytes(triangles) + 2 * SurfaceFinder::EstimateBytes(2 * triangles) +
        BoxTree::EstimateBytes(3 * triangles) + EstimateKeepOutsideBytes(3 * triangles) +
        EstimateResultBytes(3 * vertices, 3 * triangles);
    // Cutting where it crosses takes up to a fifth more, as measured. Small models can have many
    // crossings for each triangle.
    constexpr std::uint64_t kForCrossings = 100'000;
    return once + once / 4 + kForCrossings;
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    const MemoryClaim claim(context.memory(), OwnBytes(mesh));
    const auto three = [&](std::string_view x, std::string_view y, std::string_view z) {
      return Vec3d{Setting(settings, x), Setting(settings, y), Setting(settings, z)};
    };
    const Vec3d way = three("way_x", "way_y", "way_z");
    return Thickener(mesh,
                     {.thickness_mm = Setting(settings, "thickness"),
                      .other_side = Setting(settings, "other_side") > 0.5,
                      .may_cut = Setting(settings, "may_cut") > 0.5,
                      .way = Length(way) > 0 ? std::optional(Normalized(way)) : std::nullopt,
                      .size = three("mm_x", "mm_y", "mm_z")},
                     context)
        .Run(selection);
  }

 private:
  // The lists of Thickener and BackSide.
  static std::uint64_t OwnBytes(const Mesh& mesh) {
    constexpr std::uint64_t kForTriangle = 260;
    constexpr std::uint64_t kForVertex = 220;
    return mesh.triangles().size() * kForTriangle + mesh.vertices().size() * kForVertex;
  }
};

}  // namespace

const MeshOperation& ThickenOperation() {
  static const Thicken operation;
  return operation;
}

}  // namespace mulciber
