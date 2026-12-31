#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numeric>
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

namespace mulciber {
namespace {

// A closed skin that is still at some distance from the old surface.
struct Skin {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
};

// Builds a new closed surface around everything, and then lets it shrink onto the old one.
//
// First comes the surface at a small distance from the old one, on both sides. What is found inside
// of a solid is left out. Where there is enough behind the skin, it goes all the way back to the
// old surface. Otherwise it stays, so that a sheet without a thickness gets one.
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

  std::uint64_t EstimateMemory(const Mesh& mesh) const override {
    const double step = StepFor(mesh, 0);
    return SurfaceFinder::EstimateBytes(mesh.triangles().size()) +
           SkinBytes(mesh, step, kBuildingBytes + kShellBytes);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& /*selection*/,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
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
    std::vector<Vec3f> shrunk = Shrunk(skin, old, step, report(0.6, 0.75));
    const MeshPtr result = Finish(skin, std::move(shrunk), step, context);
    context.Check();
    if (!result) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    return WithSources(*result, old, 3 * step, report(0.9, 1), context);
  }

 private:
  // For each square of the grid that the skin goes through, as measured. FindShells() claims its
  // own.
  static constexpr double kBuildingBytes = 700;
  static constexpr double kShellBytes = 1200;
  static constexpr double kShrinkingBytes = 1000;

  // The precision is twice the step of the grid, and the skin is one step away at first.
  static double StepFor(const Mesh& mesh, double precision_mm) {
    constexpr double kPartOfSize = 1.0 / 200;
    // Finer ones would need too many triangles.
    constexpr double kMostStepsAcross = 700;
    const double size = Length(mesh.bounds().maximum - mesh.bounds().minimum);
    const double precision = precision_mm > 0 ? precision_mm : size * kPartOfSize;
    return std::max(precision / 2, std::sqrt(AreaOf(mesh)) / kMostStepsAcross);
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

  // Where the vertices of a skin at `distance` from the surface end up.
  static std::vector<Vec3f> Shrunk(const Skin& skin, const SurfaceFinder& old, double distance,
                                   const std::function<void(double)>& report) {
    const std::size_t count = skin.vertices.size();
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
              start + DistanceAlong(finder, ToDouble(skin.vertices[i]) - normals[i] * start,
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
          }
          result[i] = ToFloat(place + way);
        },
        report);
    return result;
  }

  // With fewer triangles, if that works. Null if none of it is closed.
  static MeshPtr Finish(const Skin& skin, std::vector<Vec3f> shrunk, double step,
                        OperationContext& context) {
    const double most_mm = 0.2 * step;
    MeshPtr best;
    std::size_t fewest = std::numeric_limits<std::size_t>::max();
    // In narrow corners, the skin can fold over itself on its way back. Evening out such places
    // opens nearly all of them.
    constexpr int kRounds = 4;
    for (int round = 0; round < kRounds; ++round) {
      const MeshPtr result = Simplest(shrunk, skin.triangles, most_mm, context);
      if (!result) {
        break;
      }
      CrossingOptions options;
      options.should_stop = [&context] { return context.is_canceled(); };
      const auto crossings = FindCrossings(*result, options);
      context.Check();
      if (!crossings) {
        break;
      }
      if (crossings->lines.size() < fewest) {
        best = result;
        fewest = crossings->lines.size();
      }
      if (fewest == 0 || round + 1 == kRounds) {
        break;
      }
      EvenOut(shrunk, skin.triangles, crossings->lines, (1.5 + round) * step);
    }
    return best ? best : Simplest(skin.vertices, skin.triangles, most_mm, context);
  }

  static MeshPtr Simplest(const std::vector<Vec3f>& vertices,
                          const std::vector<Triangle>& triangles, double error_mm,
                          OperationContext& context) {
    for (const double error : {error_mm, error_mm / 2, error_mm / 4, 0.0}) {
      context.Check();
      MeshPtr result = SimplifiedClosed(vertices, triangles, error);
      if (result && CheckMesh(*result).is_solid()) {
        return result;
      }
    }
    return nullptr;
  }

  // Moves the vertices near some lines towards the middle of their neighbors.
  static void EvenOut(std::vector<Vec3f>& vertices, std::span<const Triangle> triangles,
                      std::span<const std::array<Vec3f, 2>> lines, double reach) {
    std::vector<Box> boxes(lines.size());
    const auto extent = static_cast<float>(reach);
    for (std::size_t i = 0; i < lines.size(); ++i) {
      for (const Vec3f& end : lines[i]) {
        boxes[i].Add(Box{{end.x - extent, end.y - extent, end.z - extent},
                         {end.x + extent, end.y + extent, end.z + extent}});
      }
    }
    const BoxTree tree(boxes);
    std::vector<std::uint8_t> is_near(vertices.size());
    ForEachInParallel(
        vertices.size(),
        [&](std::size_t i) {
          const Vec3f& v = vertices[i];
          tree.ForEachMeeting(Box{{v.x, v.y, v.z}, {v.x, v.y, v.z}}, [&](std::uint32_t /*line*/) {
            is_near[i] = 1;
            return true;
          });
        },
        [](double /*part*/) {});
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
