#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/parallel.h"
#include "core/geometry/surface_finder.h"
#include "core/mesh_ops/api/mesh_operation.h"
#include "core/mesh_ops/simplify/edge_joiner.h"

namespace mulciber {
namespace {

Vec3d CornerOf(std::span<const Vec3f> vertices, const Triangle& t, std::size_t corner) {
  return ToDouble(vertices[t.at(corner)]);
}

Vec3d NormalOf(std::span<const Vec3f> vertices, const Triangle& t) {
  const Vec3d a = CornerOf(vertices, t, 0);
  return Cross(CornerOf(vertices, t, 1) - a, CornerOf(vertices, t, 2) - a);
}

// The farthest that the new surface is from the old one, and the other way round.
class Ruler {
 public:
  explicit Ruler(const Mesh& mesh) : mesh_(mesh), old_(mesh), owner_(mesh.vertices().size()) {
    for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
      for (const std::uint32_t corner : mesh.triangles()[i]) {
        owner_[corner] = i;
      }
      area_ += Length(NormalOf(mesh.vertices(), mesh.triangles()[i]));
    }
  }

  // Marks the corners of old triangles that are farther than `most` from the new ones.
  double Measure(std::span<const Triangle> triangles, double most, std::span<std::uint8_t> is_far,
                 OperationContext& context) const {
    if (triangles.empty()) {
      return std::numeric_limits<double>::infinity();
    }
    std::atomic<double> farthest = 0;
    std::mutex mutex;
    const auto add = [&](double distance, std::uint32_t old_triangle) {
      const std::lock_guard lock(mutex);
      farthest = std::max(farthest.load(), distance);
      if (distance > most) {
        for (const std::uint32_t corner : mesh_.triangles()[old_triangle]) {
          is_far[corner] = 1;
        }
      }
    };
    // Most places are nearer than something before, and then it isn't needed how near.
    const auto is_nearer = [&](const SurfaceFinder& surface, const Vec3d& place,
                               std::uint32_t& guess) {
      const auto found = surface.FindWithin(place, std::min(farthest.load(), most), guess);
      guess = found.value_or(guess);
      return found.has_value();
    };
    const auto check = [&](double /*fraction*/) { context.Check(); };
    constexpr float kNotMeasured = -1;
    std::vector<float> distances(mesh_.vertices().size(), kNotMeasured);
    for (const Triangle& t : triangles) {
      distances[t[0]] = distances[t[1]] = distances[t[2]] = 0;
    }
    const SurfaceFinder now(mesh_.vertices(), triangles);
    ForEachInParallel(
        mesh_.triangles().size(),
        [&](std::size_t i) {
          const auto triangle = static_cast<std::uint32_t>(i);
          std::uint32_t guess = 0;
          for (const std::uint32_t corner : mesh_.triangles()[i]) {
            // Each corner only for one of its triangles.
            if (owner_[corner] != i || distances[corner] != kNotMeasured) {
              continue;
            }
            const Vec3d place = ToDouble(mesh_.vertices()[corner]);
            // This is no farther than that.
            distances[corner] = static_cast<float>(std::min(farthest.load(), most));
            if (!is_nearer(now, place, guess)) {
              const NearestPlace nearest = now.NearestTo(place);
              distances[corner] = static_cast<float>(nearest.distance);
              guess = nearest.facet;
              add(nearest.distance, triangle);
            }
          }
        },
        check);
    // About as many places as there were triangles, spread evenly.
    const double unit = area_ / static_cast<double>(mesh_.triangles().size());
    // Between the old corners, only where it can be farther than at the farthest corner.
    const double known = std::min(farthest.load(), most);
    ForEachInParallel(
        mesh_.triangles().size(),
        [&](std::size_t i) {
          const Triangle& t = mesh_.triangles()[i];
          const Vec3d a = CornerOf(mesh_.vertices(), t, 0);
          const Vec3d b = CornerOf(mesh_.vertices(), t, 1);
          const Vec3d c = CornerOf(mesh_.vertices(), t, 2);
          const double longest = std::max({Length(b - a), Length(c - b), Length(a - c)});
          const double most_at_corner =
              std::max({distances[t[0]], distances[t[1]], distances[t[2]]});
          // Nothing in a triangle is farther from the nearest corner than this.
          constexpr double kReach = 0.578;
          if (most_at_corner == 0 || most_at_corner + kReach * longest <= known) {
            return;
          }
          std::uint32_t guess = 0;
          ForEachPlace(t, unit, [&](const Vec3d& place) {
            if (!is_nearer(now, place, guess)) {
              const NearestPlace nearest = now.NearestTo(place);
              guess = nearest.facet;
              add(nearest.distance, static_cast<std::uint32_t>(i));
            }
          });
        },
        check);
    // The new ones have old corners.
    ForEachInParallel(
        triangles.size(),
        [&](std::size_t i) {
          std::uint32_t guess = owner_[triangles[i][0]];
          ForEachPlace(triangles[i], unit, [&](const Vec3d& place) {
            if (!is_nearer(old_, place, guess)) {
              const NearestPlace nearest = old_.NearestTo(place);
              guess = nearest.facet;
              add(nearest.distance, nearest.facet);
            }
          });
        },
        check);
    return farthest;
  }

  const SurfaceFinder& old() const { return old_; }

 private:
  template <typename Visit>
  void ForEachPlace(const Triangle& t, double unit, const Visit& visit) const {
    constexpr double kMostSteps = 64;
    const double area = Length(NormalOf(mesh_.vertices(), t));
    const int steps =
        unit > 0 ? static_cast<int>(std::clamp(std::ceil(std::sqrt(area / unit)), 2.0, kMostSteps))
                 : 2;
    const Vec3d a = CornerOf(mesh_.vertices(), t, 0);
    const Vec3d along = (CornerOf(mesh_.vertices(), t, 1) - a) * (1.0 / steps);
    const Vec3d across = (CornerOf(mesh_.vertices(), t, 2) - a) * (1.0 / steps);
    for (int i = 0; i <= steps; ++i) {
      for (int k = 0; i + k <= steps; ++k) {
        if (i != steps && k != steps && i + k != 0) {
          visit(a + along * i + across * k);
        }
      }
    }
  }

  const Mesh& mesh_;
  SurfaceFinder old_;
  std::vector<std::uint32_t> owner_;  // One of the triangles at each vertex.
  double area_ = 0;
};

// Simplifies in stages. Small steps first give better triangles, and end at a count with the least
// change. The last one can be done again alone.
class Stages {
 public:
  // `allowed` can change between runs.
  Stages(const Mesh& mesh, const SurfaceFinder& old, std::span<const float> allowed,
         std::size_t target, OperationContext& context)
      : mesh_(mesh), old_(old), allowed_(allowed), target_(target), context_(context) {}

  void Run(double most_mm, double start, double end, BudgetVector<Triangle>& triangles,
           BudgetVector<TriangleSource>& sources) {
    const double size = Length(mesh_.bounds().maximum - mesh_.bounds().minimum);
    const double factor = target_ == 0 ? 3 : 1.7;
    std::vector<double> limits = {most_mm};
    const double first = target_ == 0 ? most_mm / 10 : size * 1e-5;
    while (limits.back() > first && limits.back() > 0) {
      limits.push_back(limits.back() / factor);
    }
    if (!saved_) {
      saved_mm_ = 0;
    }
    EdgeJoiner joiner = saved_ ? EdgeJoiner(*saved_) : EdgeJoiner(mesh_, old_, allowed_, context_);
    const std::size_t before = mesh_.triangles().size();
    for (std::size_t i = limits.size(); i-- > 0 && joiner.triangle_count() > target_;) {
      if (limits[i] <= saved_mm_) {
        continue;
      }
      // Which stage is the last isn't known if it ends at a count.
      if (i + 1 < limits.size() && (target_ != 0 || i == 0)) {
        saved_.reset();
        saved_.emplace(joiner);
        saved_mm_ = limits[i + 1];
      }
      const double done = static_cast<double>(before - joiner.triangle_count()) /
                          static_cast<double>(before - target_);
      joiner.Reduce(limits[i], target_, start + (end - start) * done, end);
    }
    joiner.Finish(triangles, sources);
  }

  // The next run begins from the start.
  void Forget() { saved_.reset(); }

 private:
  const Mesh& mesh_;
  const SurfaceFinder& old_;
  std::span<const float> allowed_;
  std::size_t target_;
  OperationContext& context_;
  std::optional<EdgeJoiner> saved_;
  double saved_mm_ = 0;  // The limit of the last stage that it went through.
};

class Simplify : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    constexpr double kMostTriangles = 4e9;
    static const OperationInfo own_info{
        .id = "simplify",
        .version = 1,
        .name = "Simplify",
        .doing = "Simplifying",
        .settings = {{.id = "change_mm",
                      .name = "Largest change",
                      .initial = 0.05,
                      .maximum = 1e6,
                      .is_length = true},
                     {.id = "triangles",
                      .name = "Triangles, or 0 for only the largest change",
                      .maximum = kMostTriangles,
                      .is_whole = true}},
        .settles = false};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    const std::uint64_t result = triangles * (sizeof(Triangle) + sizeof(TriangleSource));
    return vertices * (sizeof(float) + 1) + result + EstimateRuler(mesh) +
           // The stage before the last is kept.
           EdgeJoiner::EstimateBytes(vertices, triangles) +
           std::max({EdgeJoiner::EstimateBytes(vertices, triangles) +
                         EdgeJoiner::EstimateWorkBytes(vertices),
                     SurfaceFinder::EstimateBytes(triangles) + vertices * (sizeof(float) + 1),
                     EstimateResultBytes(vertices, triangles)});
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    const auto target = static_cast<std::size_t>(Setting(settings, "triangles"));
    const double most_mm = Setting(settings, "change_mm");
    const std::size_t before = mesh.triangles().size();
    if (before <= target) {
      return {};
    }
    BudgetVector<float> allowed = AllowedChange(mesh, selection, context);
    const MemoryClaim claim(context.memory(), EstimateRuler(mesh));
    const Ruler ruler(mesh);
    context.ReportProgress(0.05);
    const double size = Length(mesh.bounds().maximum - mesh.bounds().minimum);
    // Not everything between the places that are looked at is seen. Without some room, there would
    // often be a second try for a few triangles.
    constexpr double kRoom = 0.87;
    double limit = std::min(most_mm * kRoom, size);
    std::optional<bool> had_crossings;
    Stages stages(mesh, ruler.old(), allowed, target, context);
    constexpr int kTries = 12;
    bool was_too_far = false;
    for (int i = 0; i < kTries; ++i) {
      // Most often, the first try is good.
      constexpr double kLast = 0.95;
      const double start = kLast - (kLast - 0.05) / (1 << i);
      const double end = kLast - (kLast - 0.05) / (2 << i);
      BudgetVector<Triangle> triangles(context.memory());
      BudgetVector<TriangleSource> sources(context.memory());
      stages.Run(limit, start, end, triangles, sources);
      if (triangles.size() == before) {
        return {};
      }
      BudgetVector<std::uint8_t> is_far(allowed.size(), 0, context.memory());
      const double moved = Measure(ruler, triangles, most_mm, is_far, context);
      if (moved <= most_mm &&
          !MarkCrossings(mesh, triangles, moved, had_crossings, is_far, context)) {
        OperationResult result = MakeOperationResult(mesh.vertices(), triangles, sources,
                                                     before - triangles.size(), context);
        result.largest_move_mm = moved;
        return result;
      }
      // To reach a count, the rest must not become worse instead.
      constexpr double kMore = 1.5;
      limit = std::min(limit, moved * kMore);
      // There it has to be more careful. What is too far mostly comes from the last stage. If doing
      // that again didn't help, the old triangles stay as they are.
      const bool is_too_far = moved > most_mm;
      const bool did_help = !is_too_far || !was_too_far;
      was_too_far = is_too_far;
      if (!is_too_far || !did_help) {
        stages.Forget();
      }
      constexpr double kLess = 0.3;
      const auto less = static_cast<float>(did_help ? std::min(limit, moved) * kLess : 0);
      for (std::size_t vertex = 0; vertex < is_far.size(); ++vertex) {
        if (is_far[vertex] != 0) {
          allowed[vertex] = std::min(allowed[vertex] * static_cast<float>(kLess), less);
        }
      }
    }
    return {};
  }

 private:
  static std::uint64_t EstimateRuler(const Mesh& mesh) {
    return SurfaceFinder::EstimateBytes(mesh.triangles().size()) +
           mesh.vertices().size() * sizeof(std::uint32_t);
  }

  // Nothing at the corners of triangles that aren't selected.
  static BudgetVector<float> AllowedChange(const Mesh& mesh, const MeshSelection& selection,
                                           OperationContext& context) {
    BudgetVector<float> result(mesh.vertices().size(), std::numeric_limits<float>::max(),
                               context.memory());
    if (selection.triangles.empty()) {
      return result;
    }
    BudgetVector<std::uint8_t> is_chosen(mesh.triangles().size(), 0, context.memory());
    for (const std::uint32_t triangle : selection.triangles) {
      is_chosen.at(triangle) = 1;
    }
    // Those in the same place too, or a gap would open there.
    BudgetVector<std::uint32_t> joined(result.size(), 0, context.memory());
    {
      const MemoryClaim claim(context.memory(), EstimateJoining(result.size()));
      std::ranges::copy(JoinVertices(mesh.vertices()), joined.begin());
    }
    for (std::size_t i = 0; i < is_chosen.size(); ++i) {
      if (is_chosen[i] == 0) {
        for (const std::uint32_t corner : mesh.triangles()[i]) {
          result[joined[corner]] = 0;
        }
      }
    }
    for (std::size_t i = 0; i < result.size(); ++i) {
      result[i] = std::min(result[i], result[joined[i]]);
    }
    return result;
  }

  static double Measure(const Ruler& ruler, std::span<const Triangle> triangles, double most_mm,
                        std::span<std::uint8_t> is_far, OperationContext& context) {
    const MemoryClaim claim(context.memory(), SurfaceFinder::EstimateBytes(triangles.size()) +
                                                  is_far.size() * sizeof(float));
    return ruler.Measure(triangles, most_mm, is_far, context);
  }

  // Marks where the new surface passes through itself, though the old one didn't. False if there is
  // no such place.
  static bool MarkCrossings(const Mesh& mesh, std::span<const Triangle> now, double moved,
                            std::optional<bool>& had_crossings, std::span<std::uint8_t> is_far,
                            OperationContext& context) {
    const Mesh::CreateResult made =
        Mesh::Create({mesh.vertices().begin(), mesh.vertices().end()}, {now.begin(), now.end()});
    if (!std::holds_alternative<MeshPtr>(made)) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    CrossingOptions options;
    options.should_stop = [&context] { return context.is_canceled(); };
    const auto has_any = [&](const Mesh& of) {
      CrossingOptions first = options;
      first.max_lines = 1;
      const std::optional<Crossings> found = FindCrossings(of, first);
      context.Check();
      return found && !found->lines.empty();
    };
    if (had_crossings.value_or(false) || !has_any(*std::get<MeshPtr>(made))) {
      return false;
    }
    if (!had_crossings) {
      had_crossings = has_any(mesh);
      if (*had_crossings) {
        return false;
      }
    }
    const std::optional<Crossings> crossings = FindCrossings(*std::get<MeshPtr>(made), options);
    context.Check();
    if (!crossings) {
      return false;
    }
    std::vector<Box> boxes(mesh.triangles().size());
    for (std::size_t i = 0; i < boxes.size(); ++i) {
      for (const std::uint32_t corner : mesh.triangles()[i]) {
        boxes[i].Add(mesh.vertices()[corner]);
      }
    }
    const BoxTree tree(boxes);
    const auto reach = static_cast<float>(moved);
    for (const auto& line : crossings->lines) {
      Box box;
      box.Add(line[0]);
      box.Add(line[1]);
      for (std::size_t axis = 0; axis < 3; ++axis) {
        box.minimum.at(axis) -= reach;
        box.maximum.at(axis) += reach;
      }
      tree.ForEachMeeting(box, [&](std::uint32_t triangle) {
        for (const std::uint32_t corner : mesh.triangles()[triangle]) {
          is_far[corner] = 1;
        }
      });
    }
    return true;
  }
};

}  // namespace

const MeshOperation& SimplifyOperation() {
  static const Simplify operation;
  return operation;
}

}  // namespace mulciber
