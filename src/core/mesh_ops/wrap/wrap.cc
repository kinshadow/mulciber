#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/crossings.h"
#include "core/geometry/level_surface.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/parallel.h"
#include "core/geometry/shells.h"
#include "core/geometry/sides.h"
#include "core/geometry/surface_finder.h"
#include "core/geometry/surface_rays.h"
#include "core/mesh_ops/api/mesh_operation.h"
#include "core/mesh_ops/wrap/area.h"
#include "core/mesh_ops/wrap/inner_edges.h"

namespace mulciber {
namespace {

// Builds a new closed surface around everything, and then lets it shrink onto the old one.
//
// First comes the surface at a small distance from the old one, on both sides. What is found inside
// of a solid is left out. Where there is enough behind the skin, it goes all the way back to the
// old surface. Otherwise it stays, so that a sheet without a thickness gets one.
//
// With selected triangles, only these are replaced. See Area.
class Wrap : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{
        .id = "wrap",
        .version = 1,
        .name = "Wrap in a new surface",
        .doing = "Wrapping",
        // At 0, the precision depends on the size, and only gaps that are smaller are closed.
        .settings = {{.id = "precision",
                      .name = "Precision, or 0 for one that fits",
                      .maximum = 100,
                      .is_length = true},
                     {.id = "gap", .name = "Close gaps up to", .maximum = 1000, .is_length = true}},
        .settles = false};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh, const OperationSettings& settings) const override {
    const double step = StepFor(mesh, Setting(settings, "precision"));
    return SurfaceFinder::EstimateBytes(mesh.triangles().size()) +
           SkinBytes(mesh, step, kBuildingBytes + kShellBytes);
  }

  OperationSettings Adjusted(const Mesh& mesh, const OperationSettings& settings) const override {
    return {{"precision", 2 * StepFor(mesh, Setting(settings, "precision"))},
            {"gap", Setting(settings, "gap")}};
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    if (selection.empty()) {
      return RunOnAll(mesh, settings, context);
    }
    return selection.triangles.empty() ? OperationResult()
                                       : RunOnArea(mesh, selection.triangles, settings, context);
  }

 private:
  OperationResult RunOnAll(const Mesh& mesh, const OperationSettings& settings,
                           OperationContext& context) const {
    const double step = StepFor(mesh, Setting(settings, "precision"));
    if (mesh.triangles().empty() || step <= 0) {
      return {};
    }
    const MemoryClaim claim(context.memory(),
                            SurfaceFinder::EstimateBytes(mesh.triangles().size()) +
                                SkinBytes(mesh, step, kBuildingBytes));
    const auto report = [&context](double from, double to) {
      return [&context, from, to](double part) {
        context.ReportProgress(from + (to - from) * part);
        context.Check();
      };
    };
    const SurfaceFinder old(mesh);
    const double gap = Setting(settings, "gap");
    // It must be able to go back by at least a step.
    Skin skin = gap > 2 * step ? ClosedOver(old, mesh.bounds(), std::max(gap / 2, 2 * step), step,
                                            report(0, 0.3), report(0.3, 0.6), context)
                               : Around(old, mesh.bounds(), step, step, report(0, 0.6));
    KeepOuter(skin, old, context);
    if (skin.triangles.empty()) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    // As much again as finding the shells took, which is over.
    const MemoryClaim shrinking(context.memory(), SkinBytes(mesh, step, kShrinkingBytes));
    std::vector<Footing> footings;
    std::vector<Vec3f> shrunk = Shrunk(skin, old, step, footings, report(0.6, 0.75));
    Skin sharp{std::move(shrunk), skin.triangles};
    const std::vector<Vec3f> bevel =
        ReachIntoEdges(sharp.vertices, sharp.triangles, footings, old, step, context);
    const MeshPtr result =
        Finish(skin, std::move(sharp), bevel, step, MostErrorFor(mesh, step), context);
    context.Check();
    if (!result) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    return WithSources(*result, old, 3 * step, report(0.9, 1), context);
  }

  OperationResult RunOnArea(const Mesh& mesh, const std::vector<std::uint32_t>& selected,
                            const OperationSettings& settings, OperationContext& context) const {
    const MeshPtr own = PartOf(mesh, selected);
    const double step = StepFor(*own, Setting(settings, "precision"));
    const double gap = Setting(settings, "gap");
    if (step <= 0) {
      return {};
    }
    const Area area(mesh, selected, step, 8 * step + gap, context);
    const Mesh& around = area.surroundings();
    const MemoryClaim claim(context.memory(),
                            SurfaceFinder::EstimateBytes(around.triangles().size()) +
                                SkinBytes(around, step, kBuildingBytes));
    const auto report = [&context](double from, double to) {
      return [&context, from, to](double part) {
        context.ReportProgress(from + (to - from) * part);
        context.Check();
      };
    };
    const SurfaceFinder old(around);
    Skin skin = gap > 2 * step ? ClosedOver(old, around.bounds(), std::max(gap / 2, 2 * step), step,
                                            report(0, 0.3), report(0.3, 0.6), context)
                               : Around(old, around.bounds(), step, step, report(0, 0.6));
    KeepOuter(skin, old, context);
    if (skin.triangles.empty()) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    if (!area.is_separate()) {
      skin = area.FrontOf(skin, old);
    }
    const MemoryClaim shrinking(context.memory(), SkinBytes(around, step, kShrinkingBytes));
    std::vector<Footing> footings;
    std::vector<Vec3f> shrunk = Shrunk(skin, old, step, footings, report(0.6, 0.75));
    Skin sharp{std::move(shrunk), skin.triangles};
    const std::vector<Vec3f> bevel =
        ReachIntoEdges(sharp.vertices, sharp.triangles, footings, old, step, context);
    if (!area.is_separate()) {
      sharp = area.Cut(std::move(sharp), old);
    }
    const MeshPtr patch = Finish(skin, std::move(sharp), bevel, step, MostErrorFor(*own, step),
                                 context, !area.is_separate());
    context.Check();
    if (!patch) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    const Area::Joined joined = area.JoinedWith(*patch);
    return WithSources(mesh, joined, report(0.9, 1), context);
  }

  static MeshPtr PartOf(const Mesh& mesh, const std::vector<std::uint32_t>& triangles) {
    std::vector<Vec3f> vertices;
    std::vector<Triangle> own;
    for (const std::uint32_t triangle : triangles) {
      const auto first = static_cast<std::uint32_t>(vertices.size());
      for (const std::uint32_t corner : mesh.triangles()[triangle]) {
        vertices.push_back(mesh.vertices()[corner]);
      }
      own.push_back({first, first + 1, first + 2});
    }
    auto result = Mesh::Create(std::move(vertices), std::move(own));
    if (!std::holds_alternative<MeshPtr>(result)) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    return std::get<MeshPtr>(std::move(result));
  }

  // For each square of the grid that the skin goes through, as measured. FindShells() claims its
  // own.
  static constexpr double kBuildingBytes = 700;
  static constexpr double kShellBytes = 1200;
  static constexpr double kShrinkingBytes = 1000;

  // The precision is twice the step of the grid, and the skin is one step away at first.
  static double StepFor(const Mesh& mesh, double precision_mm) {
    constexpr double kPartOfSize = 1.0 / 200;
    // Finer ones would have more sides than Side can count. Memory and time end most of them long
    // before, which the user is told.
    constexpr double kMostStepsAcross = 8000;
    const double size = Length(mesh.bounds().maximum - mesh.bounds().minimum);
    const double precision = precision_mm > 0 ? precision_mm : size * kPartOfSize;
    return std::max(precision / 2, std::sqrt(AreaOf(mesh)) / kMostStepsAcross);
  }

  // How far leaving out triangles may move the surface. With a fine precision, a tenth of a step is
  // less than how rough a scan is. Hardly any triangle could be left out, which takes very long.
  static double MostErrorFor(const Mesh& mesh, double step) {
    const double size = Length(mesh.bounds().maximum - mesh.bounds().minimum);
    return std::clamp(size / 4000, 0.1 * step, 0.2 * step);
  }

  static double AreaOf(const Mesh& mesh) {
    double area = 0;
    for (const Triangle& t : mesh.triangles()) {
      const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
      area +=
          Length(Cross(ToDouble(mesh.vertices()[t[1]]) - a, ToDouble(mesh.vertices()[t[2]]) - a));
    }
    return area / 2;
  }

  static std::uint64_t SkinBytes(const Mesh& mesh, double step, double bytes_per_square) {
    if (step <= 0) {
      return 0;
    }
    // On both sides of the surface.
    const double squares = 2 * AreaOf(mesh) / (step * step);
    return static_cast<std::uint64_t>(squares * bytes_per_square);
  }

  // Everything at one distance from the surface, facing away from it.
  static Skin Around(const SurfaceFinder& surface, const Bounds& bounds, double distance,
                     double step, const std::function<void(double)>& report) {
    LevelSurface level = MakeLevelSurface(
        surface, bounds,
        {.distance_mm = distance, .step_mm = step, .margin_mm = distance, .report = report});
    for (Triangle& t : level.triangles) {
      std::swap(t[1], t[2]);
    }
    return {MovedToLevel(surface, level.places, distance, step, report),
            std::move(level.triangles)};
  }

  // Goes farther away at first, where gaps are closed, and then back.
  static Skin ClosedOver(const SurfaceFinder& surface, const Bounds& bounds, double reach,
                         double step, const std::function<void(double)>& first_report,
                         const std::function<void(double)>& second_report,
                         OperationContext& context) {
    constexpr double kStepsInReach = 3;
    Skin wide = Around(surface, bounds, reach, std::max(step, reach / kStepsInReach), first_report);
    KeepOuter(wide, surface, context);
    if (wide.triangles.empty()) {
      return wide;
    }
    const SurfaceFinder outline(wide.vertices, wide.triangles);
    Bounds wide_bounds = bounds;
    const Vec3d margin = Vec3d{1, 1, 1} * reach;
    wide_bounds.minimum = wide_bounds.minimum - margin;
    wide_bounds.maximum = wide_bounds.maximum + margin;
    LevelSurface level = MakeLevelSurface(
        outline, wide_bounds,
        {.distance_mm = reach - step,
         .step_mm = step,
         .is_wanted = [&outline](const Vec3d& place) { return IsInside(outline, place); },
         .report = second_report});
    Skin result;
    result.vertices = MovedToLevel(outline, level.places, reach - step, step, second_report);
    // Shells on the far side of the outline are no part of this.
    const Shells shells = ShellsOf(result.vertices, level.triangles, context);
    std::vector<std::uint8_t> is_kept(shells.shells.size());
    for (std::size_t i = 0; i < is_kept.size(); ++i) {
      const std::uint32_t corner = level.triangles[shells.shells[i].first_triangle][0];
      is_kept[i] = IsInside(outline, level.places[corner]) ? 1 : 0;
    }
    for (std::size_t i = 0; i < level.triangles.size(); ++i) {
      if (is_kept[shells.numbers[i]] != 0) {
        result.triangles.push_back(level.triangles[i]);
      }
    }
    return result;
  }

  static Shells ShellsOf(std::span<const Vec3f> vertices, std::span<const Triangle> triangles,
                         OperationContext& context) {
    MemoryBudget& memory = context.memory();
    const auto across = SideTable(triangles, vertices.size(), memory).Across(memory);
    return FindShells(vertices, triangles, across, memory, [&context] { context.Check(); });
  }

  // Leaves out the shells inside of what is solid. A space that the old surface faces is meant to
  // be there, and stays.
  static void KeepOuter(Skin& skin, const SurfaceFinder& old, OperationContext& context) {
    const Shells shells = ShellsOf(skin.vertices, skin.triangles, context);
    const std::size_t count = shells.shells.size();
    std::vector<double> facing(count);
    ForEachSample(shells, [&](std::uint32_t triangle, std::uint32_t shell) {
      const Triangle& t = skin.triangles[triangle];
      const Vec3d a = ToDouble(skin.vertices[t[0]]);
      const Vec3d b = ToDouble(skin.vertices[t[1]]);
      const Vec3d c = ToDouble(skin.vertices[t[2]]);
      const Vec3d middle = (a + b + c) * (1.0 / 3);
      const NearestPlace nearest = old.NearestTo(middle);
      const Facet& facet = old.facets()[nearest.facet];
      const double side =
          Dot(Cross(facet[1] - facet[0], facet[2] - facet[0]), middle - nearest.point);
      facing[shell] += side > 0 ? 1 : -1;
    });
    // Whether it is a space that is meant to be there. If the outside sees the back of everything,
    // it is all inside out.
    const auto is_space = [&](std::uint32_t shell) {
      std::uint32_t outermost = shell;
      while (shells.shells[outermost].around != Shells::kNone) {
        outermost = shells.shells[outermost].around;
      }
      return outermost != shell && facing[shell] * (facing[outermost] < 0 ? -1 : 1) > 0;
    };
    std::vector<std::uint8_t> is_kept(count);
    for (std::uint32_t i = 0; i < count; ++i) {
      const Shells::Shell& shell = shells.shells[i];
      if (shell.volume_mm3 < 0) {
        is_kept[i] = is_space(i) ? 1 : 0;
      } else {
        is_kept[i] = shell.around == Shells::kNone || is_space(shell.around) ? 1 : 0;
      }
    }
    std::vector<Triangle> kept;
    for (std::size_t i = 0; i < skin.triangles.size(); ++i) {
      if (is_kept[shells.numbers[i]] != 0) {
        kept.push_back(skin.triangles[i]);
      }
    }
    skin.triangles = std::move(kept);
  }

  // Visits up to a few hundred triangles of each shell.
  template <typename Visit>
  static void ForEachSample(const Shells& shells, const Visit& visit) {
    constexpr std::size_t kSamples = 200;
    std::vector<std::size_t> seen(shells.shells.size());
    for (std::uint32_t i = 0; i < shells.numbers.size(); ++i) {
      const std::uint32_t shell = shells.numbers[i];
      const std::size_t every =
          std::max<std::size_t>(shells.shells[shell].triangle_count / kSamples, 1);
      if (seen[shell]++ % every == 0) {
        visit(i, shell);
      }
    }
  }

  // Where the vertices of a skin at `distance` from the surface end up, and what they are on there.
  static std::vector<Vec3f> Shrunk(const Skin& skin, const SurfaceFinder& old, double distance,
                                   std::vector<Footing>& footings,
                                   const std::function<void(double)>& report) {
    const std::size_t count = skin.vertices.size();
    footings.assign(count, {});
    std::vector<Vec3d> normals(count);
    for (const Triangle& t : skin.triangles) {
      const Vec3d a = ToDouble(skin.vertices[t[0]]);
      const Vec3d normal =
          Cross(ToDouble(skin.vertices[t[1]]) - a, ToDouble(skin.vertices[t[2]]) - a);
      for (const std::uint32_t corner : t) {
        normals[corner] = normals[corner] + normal;
      }
    }
    const SurfaceFinder finder(skin.vertices, skin.triangles);
    // Not quite all the way, since many vertices would come to the same place at an edge.
    const double most = 0.97 * distance;
    // How far each vertex can go. A sheet is as thick as the skin is away from both of its sides.
    std::vector<double> ways(count);
    ForEachInParallel(
        count,
        [&](std::size_t i) {
          const double length = Length(normals[i]);
          if (length <= 0) {
            return;
          }
          normals[i] = normals[i] * (1 / length);
          const double start = 0.05 * distance;
          const double behind =
              start + DistanceOut(finder, ToDouble(skin.vertices[i]) - normals[i] * start,
                                  normals[i] * -1.0, 5 * distance);
          ways[i] = std::clamp((behind - 2 * distance) / 2, 0.0, most);
        },
        report);
    // The ray of one vertex can miss what is right beside it.
    constexpr int kRounds = 2;
    for (int round = 0; round < kRounds; ++round) {
      std::vector<double> next = ways;
      for (const Triangle& t : skin.triangles) {
        const double least = std::min({ways[t[0]], ways[t[1]], ways[t[2]]});
        for (const std::uint32_t corner : t) {
          next[corner] = std::min(next[corner], least);
        }
      }
      ways = std::move(next);
    }
    std::vector<Vec3f> result(count);
    ForEachInParallel(
        count,
        [&](std::size_t i) {
          const Vec3d place = ToDouble(skin.vertices[i]);
          const Vec3d back = normals[i] * -ways[i];
          // Over a gap there is nothing to go to, so it only goes back by as much as elsewhere.
          // Between the two it changes evenly, since the skin would cross itself at a jump.
          constexpr double kFar = 1.4;
          const NearestPlace nearest = old.NearestTo(place, kFar * distance);
          Vec3d way = back;
          if (nearest.distance > 0 && nearest.distance < kFar * distance) {
            // All end at the same distance, even if they weren't quite at the same before.
            const double length = nearest.distance - (distance - ways[i]);
            const Vec3d there = (nearest.point - place) * (length / nearest.distance);
            const double closeness =
                std::min((kFar - nearest.distance / distance) / (kFar - 1.2), 1.0);
            way = there * closeness + back * (1 - closeness);
            footings[i] = {place + way, (place - nearest.point) * (1 / nearest.distance),
                           closeness >= 1 && ways[i] >= most};
          }
          result[i] = ToFloat(place + way);
        },
        report);
    return result;
  }

  // With fewer triangles, if that works. Null if none of it is closed. `bevel` has the places that
  // the last vertices had before they were moved into edges.
  static MeshPtr Finish(const Skin& skin, Skin shrunk, const std::vector<Vec3f>& bevel, double step,
                        double most_mm, OperationContext& context, bool is_open = false) {
    MeshPtr best;
    std::size_t fewest = std::numeric_limits<std::size_t>::max();
    // The places where nothing is simplified.
    std::vector<std::uint8_t> is_kept(shrunk.vertices.size());
    constexpr int kTries = 4;
    for (int i = 0; i < kTries; ++i) {
      const MeshPtr result =
          Simplest(shrunk.vertices, shrunk.triangles, is_kept, most_mm, context, is_open);
      const std::optional<Crossings> crossings =
          result ? CrossingsOf(*result, context) : std::nullopt;
      if (!crossings) {
        break;
      }
      if (crossings->lines.size() < fewest) {
        best = result;
        fewest = crossings->lines.size();
      }
      if (fewest == 0 || i + 1 == kTries) {
        break;
      }
      Untangle(shrunk, bevel, crossings->lines, step, context);
      // Simplifying can make faces cross as well.
      const std::vector<std::uint8_t> is_near = AreNear(shrunk.vertices, crossings->lines, step);
      for (std::size_t vertex = 0; vertex < is_kept.size(); ++vertex) {
        is_kept[vertex] |= is_near[vertex];
      }
    }
    // At its distance, an open skin wouldn't fit to what is around it.
    return best || is_open ? best : Simplest(skin.vertices, skin.triangles, {}, most_mm, context);
  }

  // In narrow corners, the skin can fold over itself on its way back. First, vertices in edges are
  // put in order along these, which keeps the edges sharp. If that isn't enough, the skin doesn't
  // reach into the edge there, and what is left is evened out. This is done near `places`, which
  // are where the skin still crosses itself with fewer triangles. Elsewhere it has only tiny folds
  // that go away by themselves, and opening these would make edges blunt.
  static void Untangle(Skin& skin, const std::vector<Vec3f>& bevel,
                       std::span<const std::array<Vec3f, 2>> places, double step,
                       OperationContext& context) {
    std::vector<Box> boxes;
    for (const std::array<Vec3f, 2>& place : places) {
      for (const Vec3f& end : place) {
        Add(boxes.emplace_back(), end, 2 * step);
      }
    }
    const BoxTree near_places(boxes);
    constexpr int kSlidingRounds = 2;
    constexpr int kRounds = 10;
    for (int round = 0; round < kRounds; ++round) {
      std::optional<Crossings> crossings = CrossingsOf(skin.vertices, skin.triangles, context);
      if (!crossings) {
        return;
      }
      std::vector<std::array<Vec3f, 2>>& lines = crossings->lines;
      std::erase_if(lines, [&near_places](const std::array<Vec3f, 2>& line) {
        bool is_near = false;
        near_places.ForEachMeeting(BoxAt(line[0]), [&is_near](std::uint32_t /*box*/) {
          is_near = true;
          return false;
        });
        return !is_near;
      });
      if (lines.empty()) {
        return;
      }
      if (round < kSlidingRounds) {
        SlideAlongEdges(skin, bevel.size(), lines, (1 + round) * step);
        continue;
      }
      if (round > kSlidingRounds) {
        EvenOut(skin.vertices, skin.triangles, lines,
                (0.25 + 0.25 * (round - kSlidingRounds)) * step);
        continue;
      }
      const std::vector<std::uint8_t> is_near = AreNear(skin.vertices, lines, 0.5 * step);
      const std::size_t first = skin.vertices.size() - bevel.size();
      for (std::size_t i = 0; i < bevel.size(); ++i) {
        if (is_near[first + i] != 0) {
          skin.vertices[first + i] = bevel[i];
        }
      }
    }
  }

  // Moves vertices near `lines` between their neighbors in the same edge. The last `count` vertices
  // are those in edges.
  static void SlideAlongEdges(Skin& skin, std::size_t count,
                              std::span<const std::array<Vec3f, 2>> lines, double reach) {
    const std::size_t first = skin.vertices.size() - count;
    const std::vector<std::uint8_t> is_near = AreNear(skin.vertices, lines, reach);
    std::vector<std::array<std::uint32_t, 2>> sides;
    for (const Triangle& t : skin.triangles) {
      for (std::size_t k = 0; k < 3; ++k) {
        const std::uint32_t from = t.at(k);
        const std::uint32_t to = t.at((k + 1) % 3);
        // Each edge comes once from each side, so every neighbor counts once in all.
        if (from >= first && to >= first && is_near[from] != 0) {
          sides.push_back({from, to});
        }
      }
    }
    std::ranges::sort(sides);
    constexpr int kPasses = 10;
    for (int pass = 0; pass < kPasses; ++pass) {
      for (std::size_t i = 0; i < sides.size();) {
        const std::uint32_t vertex = sides[i][0];
        Vec3d sum;
        std::size_t neighbors = 0;
        for (; i < sides.size() && sides[i][0] == vertex; ++i) {
          sum = sum + ToDouble(skin.vertices[sides[i][1]]);
          ++neighbors;
        }
        // The last one of an edge stays.
        if (neighbors > 1) {
          skin.vertices[vertex] = ToFloat(sum * (1.0 / static_cast<double>(neighbors)));
        }
      }
    }
  }

  static std::optional<Crossings> CrossingsOf(const Mesh& mesh, OperationContext& context) {
    CrossingOptions options;
    options.max_lines = 1'000'000;
    options.should_stop = [&context] { return context.is_canceled(); };
    std::optional<Crossings> result = FindCrossings(mesh, options);
    context.Check();
    return result;
  }

  static std::optional<Crossings> CrossingsOf(const std::vector<Vec3f>& vertices,
                                              const std::vector<Triangle>& triangles,
                                              OperationContext& context) {
    const Mesh::CreateResult mesh = Mesh::Create(vertices, triangles);
    const MeshPtr* const created = std::get_if<MeshPtr>(&mesh);
    return created != nullptr ? CrossingsOf(**created, context) : std::nullopt;
  }

  static MeshPtr Simplest(const std::vector<Vec3f>& vertices,
                          const std::vector<Triangle>& triangles,
                          const std::vector<std::uint8_t>& is_kept, double error_mm,
                          OperationContext& context, bool is_open = false) {
    const SurfaceFinder skin(vertices, triangles);
    for (const double error : {error_mm, error_mm / 2, error_mm / 4, 0.0}) {
      std::vector<std::uint8_t> is_locked = is_kept;
      constexpr int kTries = 4;
      for (int i = 0; i < kTries; ++i) {
        context.Check();
        MeshPtr result = SimplifiedClosed(
            vertices, triangles, error, is_locked, [&context] { context.Check(); }, is_open);
        if (!result || !IsWhole(*result, is_open)) {
          break;
        }
        const std::vector<Box> flaps = FindFlaps(*result, skin, 8 * error_mm, context);
        if (flaps.empty()) {
          return result;
        }
        is_locked.resize(vertices.size());
        const std::vector<std::uint8_t> is_near = AreIn(vertices, flaps);
        for (std::size_t vertex = 0; vertex < is_locked.size(); ++vertex) {
          is_locked[vertex] |= is_near[vertex];
        }
      }
    }
    return nullptr;
  }

  static bool IsWhole(const Mesh& mesh, bool is_open) {
    const MeshReport report = CheckMesh(mesh);
    return is_open ? report.crowded_edges.empty() && report.misfacing_edges == 0 &&
                         report.duplicate_faces == 0
                   : report.is_solid();
  }

  // Around the corners of triangles that are farther from a skin than `most_mm`. Simplifying looks
  // at vertices, so two large triangles can come to lie on each other across an open space, as a
  // flap.
  static std::vector<Box> FindFlaps(const Mesh& mesh, const SurfaceFinder& skin, double most_mm,
                                    OperationContext& context) {
    const std::span<const Triangle> triangles = mesh.triangles();
    std::vector<std::uint8_t> is_flap(triangles.size());
    ForEachInParallel(
        triangles.size(),
        [&](std::size_t i) {
          const Triangle& t = triangles[i];
          const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
          const Vec3d b = ToDouble(mesh.vertices()[t[1]]) - a;
          const Vec3d c = ToDouble(mesh.vertices()[t[2]]) - a;
          const double longest = std::max({Length(b), Length(c), Length(c - b)});
          if (longest <= 2 * most_mm) {
            return;
          }
          constexpr double kMostParts = 12;
          const int parts =
              static_cast<int>(std::clamp(std::ceil(longest / (2 * most_mm)), 3.0, kMostParts));
          for (int j = 0; j <= parts; ++j) {
            for (int k = 0; j + k <= parts; ++k) {
              const Vec3d place =
                  a + b * (static_cast<double>(j) / parts) + c * (static_cast<double>(k) / parts);
              if (!skin.FindWithin(place, most_mm, 0)) {
                is_flap[i] = 1;
                return;
              }
            }
          }
        },
        [&context](double /*part*/) { context.Check(); });
    std::vector<Box> result;
    for (std::size_t i = 0; i < triangles.size(); ++i) {
      if (is_flap[i] != 0) {
        for (const std::uint32_t corner : triangles[i]) {
          Add(result.emplace_back(), mesh.vertices()[corner], 2 * most_mm);
        }
      }
    }
    return result;
  }

  // Makes a box large enough for all that is within `reach` of a place.
  static void Add(Box& box, const Vec3f& place, double reach) {
    const auto extent = static_cast<float>(reach);
    box.Add(Box{{place.x - extent, place.y - extent, place.z - extent},
                {place.x + extent, place.y + extent, place.z + extent}});
  }

  static Box BoxAt(const Vec3f& v) { return {{v.x, v.y, v.z}, {v.x, v.y, v.z}}; }

  // Which vertices are in any of some boxes.
  static std::vector<std::uint8_t> AreIn(std::span<const Vec3f> vertices,
                                         std::span<const Box> boxes) {
    const BoxTree tree(boxes);
    std::vector<std::uint8_t> result(vertices.size());
    ForEachInParallel(
        vertices.size(),
        [&](std::size_t i) {
          const Vec3f& v = vertices[i];
          tree.ForEachMeeting(BoxAt(v), [&](std::uint32_t /*box*/) {
            result[i] = 1;
            return true;
          });
        },
        [](double /*part*/) {});
    return result;
  }

  static std::vector<std::uint8_t> AreNear(std::span<const Vec3f> vertices,
                                           std::span<const std::array<Vec3f, 2>> lines,
                                           double reach) {
    std::vector<Box> boxes(lines.size());
    for (std::size_t i = 0; i < lines.size(); ++i) {
      for (const Vec3f& end : lines[i]) {
        Add(boxes[i], end, reach);
      }
    }
    return AreIn(vertices, boxes);
  }

  // Moves the vertices near some lines towards the middle of their neighbors.
  static void EvenOut(std::vector<Vec3f>& vertices, std::span<const Triangle> triangles,
                      std::span<const std::array<Vec3f, 2>> lines, double reach) {
    const std::vector<std::uint8_t> is_near = AreNear(vertices, lines, reach);
    std::vector<std::uint32_t> around;
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      const Triangle& t = triangles[i];
      if (is_near[t[0]] != 0 || is_near[t[1]] != 0 || is_near[t[2]] != 0) {
        around.push_back(i);
      }
    }
    struct Neighbors {
      Vec3d sum;
      double count = 0;
    };
    constexpr int kPasses = 10;
    for (int pass = 0; pass < kPasses; ++pass) {
      std::unordered_map<std::uint32_t, Neighbors> neighbors;
      for (const std::uint32_t i : around) {
        for (std::size_t k = 0; k < 3; ++k) {
          // Each edge comes once from each side, so every neighbor counts once in all.
          Neighbors& own = neighbors[triangles[i].at(k)];
          own.sum = own.sum + ToDouble(vertices[triangles[i].at((k + 1) % 3)]);
          own.count += 1;
        }
      }
      for (const auto& [vertex, own] : neighbors) {
        if (is_near[vertex] != 0) {
          vertices[vertex] = ToFloat(own.sum * (1 / own.count));
        }
      }
    }
  }

  // What isn't in the area stays what it was.
  static OperationResult WithSources(const Mesh& mesh, const Area::Joined& joined,
                                     const std::function<void(double)>& report,
                                     OperationContext& context) {
    const SurfaceFinder old(mesh);
    std::vector<std::uint32_t> added(joined.triangles.size() - joined.old.size());
    std::iota(added.begin(), added.end(), static_cast<std::uint32_t>(joined.old.size()));
    std::vector<TriangleSource> sources(joined.triangles.size());
    std::vector<double> distances(joined.triangles.size());
    ForEachInParallel(
        sources.size(),
        [&](std::size_t i) {
          if (i < joined.old.size()) {
            sources[i] = {joined.old[i], false};
            return;
          }
          const Triangle& t = joined.triangles[i];
          const Vec3d middle = (ToDouble(joined.vertices[t[0]]) + ToDouble(joined.vertices[t[1]]) +
                                ToDouble(joined.vertices[t[2]])) *
                               (1.0 / 3);
          const NearestPlace nearest = old.NearestTo(middle);
          distances[i] = nearest.distance;
          sources[i] = {nearest.facet, true};
        },
        report);
    OperationResult result = MakeOperationResult(joined.vertices, joined.triangles, sources, 1,
                                                 context, {.triangles = added});
    result.largest_move_mm = std::ranges::max(distances);
    return result;
  }

  // Each new triangle takes the color of what it is nearest to.
  static OperationResult WithSources(const Mesh& mesh, const SurfaceFinder& old, double reach,
                                     const std::function<void(double)>& report,
                                     OperationContext& context) {
    std::vector<TriangleSource> sources(mesh.triangles().size());
    std::vector<double> distances(mesh.triangles().size());
    ForEachInParallel(
        sources.size(),
        [&](std::size_t i) {
          const Triangle& t = mesh.triangles()[i];
          const Vec3d middle = (ToDouble(mesh.vertices()[t[0]]) + ToDouble(mesh.vertices()[t[1]]) +
                                ToDouble(mesh.vertices()[t[2]])) *
                               (1.0 / 3);
          const NearestPlace nearest = old.NearestTo(middle);
          distances[i] = nearest.distance;
          if (nearest.distance < reach) {
            sources[i] = {nearest.facet, true};
          }
        },
        report);
    OperationResult result =
        MakeOperationResult(mesh.vertices(), mesh.triangles(), sources, 1, context);
    result.largest_move_mm = std::ranges::max(distances);
    return result;
  }
};

}  // namespace

const MeshOperation& WrapOperation() {
  static const Wrap operation;
  return operation;
}

}  // namespace mulciber
