#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/crossings.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/parallel.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

// Evens out the surface as a filter does with sound: what changes within a few edges goes, and the
// larger shape stays. Averaging each corner with its neighbors again and again would also remove
// small changes, but shrinks the model.
//
// For one step of averaging, each corner has the weighted mean of its neighbors. Every wave on the
// surface is an eigenvector of that, with an eigenvalue from 1 for flat to -1 for the finest
// zigzag. A polynomial of the averaging step multiplies each wave by the value of the polynomial
// there, so it can be chosen what stays. Chebyshev polynomials reach a sharp choice with the fewest
// steps, and never let anything grow on the way.

// How much of a wave stays, by its eigenvalue. Never more than 1, and nearly 1 for all long waves.
class Filter {
 public:
  // Half of a wave that is this many edges long stays.
  explicit Filter(double edges) {
    if (edges <= 0) {
      factors_ = {1};  // The lowest polynomial is what was there. All of it stays.
      return;
    }
    // On even triangles, 1 - eigenvalue is about (pi / length)² for a wave of this length.
    const double at_half = std::numbers::pi * std::numbers::pi / (edges * edges);
    const auto stays = [at_half](double eigenvalue) {
      const double ratio = (1 - eigenvalue) / at_half;
      return std::exp(-std::numbers::ln2 * ratio * ratio);
    };
    std::vector<double> values(kPlaces);
    for (std::size_t i = 0; i < kPlaces; ++i) {
      values[i] = stays(std::cos(AngleOf(i)));
    }
    // The later ones become smaller quickly.
    constexpr double kSmallest = 1e-6;
    std::size_t last = 0;
    for (std::size_t n = 0; n < kPlaces; ++n) {
      double sum = 0;
      for (std::size_t i = 0; i < kPlaces; ++i) {
        sum += values[i] * std::cos(static_cast<double>(n) * AngleOf(i));
      }
      factors_.push_back(sum * (n == 0 ? 1.0 : 2.0) / static_cast<double>(kPlaces));
      if (std::abs(factors_.back()) > kSmallest) {
        last = n;
      }
    }
    factors_.resize(last + 1);
    // What is flat must stay exactly.
    double sum = 0;
    for (const double factor : factors_) {
      sum += factor;
    }
    for (double& factor : factors_) {
      factor /= sum;
    }
  }

  // Of the Chebyshev polynomials, from the lowest one.
  std::span<const double> factors() const { return factors_; }

 private:
  static constexpr std::size_t kPlaces = 256;

  static double AngleOf(std::size_t place) {
    return std::numbers::pi * (static_cast<double>(place) + 0.5) / static_cast<double>(kPlaces);
  }

  std::vector<double> factors_;
};

struct Neighbor {
  std::uint32_t vertex = 0;
  float weight = 0;
};

// The neighbors of each corner. Corners in the same place count as one, so that surfaces which
// touch there don't come apart.
class Surface {
 public:
  Surface(const Mesh& mesh, const MeshSelection& selection, OperationContext& context)
      : joined_(mesh.vertices().size(), 0, context.memory()),
        starts_(mesh.vertices().size() + 1, 0, context.memory()),
        neighbors_(mesh.triangles().size() * 6, Neighbor(), context.memory()),
        is_fixed_(mesh.vertices().size(), 0, context.memory()),
        lengths_(mesh.vertices().size(), 0, context.memory()) {
    {
      const MemoryClaim claim(context.memory(), EstimateJoining(mesh.vertices().size()));
      std::ranges::copy(JoinVertices(mesh.vertices()), joined_.begin());
    }
    context.Check();
    Collect(mesh, context);
    Merge(mesh, context);
    if (!selection.triangles.empty()) {
      FixOthers(mesh, selection, context);
    } else if (!selection.empty()) {
      FixAllBut(selection);
    }
  }

  static std::uint64_t EstimateBytes(std::uint64_t vertices, std::uint64_t triangles) {
    return vertices * (sizeof(std::uint32_t) + sizeof(std::size_t) + 1 + sizeof(float)) +
           triangles * (6 * sizeof(Neighbor) + 1) +
           std::max(EstimateJoining(vertices), vertices * sizeof(std::size_t));
  }

  std::size_t size() const { return joined_.size(); }
  // The one that stands for all in the same place.
  std::uint32_t joined(std::size_t vertex) const { return joined_[vertex]; }
  // It stays where it is: on an open edge, or at the edge of what is selected.
  bool is_fixed(std::size_t vertex) const { return is_fixed_[vertex] != 0; }
  // The usual length of its edges. Like the neighbors, only for one that stands for all.
  float length(std::size_t vertex) const { return lengths_[vertex]; }
  // The weights add up to 1.
  std::span<const Neighbor> neighbors(std::size_t vertex) const {
    return std::span(neighbors_).subspan(starts_[vertex], starts_[vertex + 1] - starts_[vertex]);
  }

 private:
  // Each triangle adds both of the others to each of its corners. Weights by the angle across from
  // the edge keep the corners in their places where the surface is flat, whatever its triangles
  // are like. They are the same in both directions, which keeps the filter stable.
  void Collect(const Mesh& mesh, OperationContext& context) {
    for (const Triangle& t : mesh.triangles()) {
      for (const std::uint32_t corner : t) {
        starts_[joined_[corner] + 1] += 2;
      }
    }
    for (std::size_t i = 1; i < starts_.size(); ++i) {
      starts_[i] += starts_[i - 1];
    }
    BudgetVector<std::size_t> next(starts_.begin(), starts_.end() - 1, context.memory());
    for (std::size_t i = 0; i < mesh.triangles().size(); ++i) {
      constexpr std::size_t kStepsBetweenChecks = 1U << 16U;
      if (i % kStepsBetweenChecks == 0) {
        context.Check();
      }
      const Triangle& t = mesh.triangles()[i];
      for (std::size_t k = 0; k < 3; ++k) {
        const std::uint32_t across = t.at(k);
        const std::uint32_t a = joined_[t.at((k + 1) % 3)];
        const std::uint32_t b = joined_[t.at((k + 2) % 3)];
        const float weight = Weight(mesh.vertices()[across], mesh.vertices()[a],  //
                                    mesh.vertices()[b]);
        neighbors_[next[a]++] = {b, weight};
        neighbors_[next[b]++] = {a, weight};
      }
    }
  }

  // The cotangent of the angle at `corner`.
  static float Weight(const Vec3f& corner, const Vec3f& a, const Vec3f& b) {
    const Vec3d to_a = ToDouble(a) - ToDouble(corner);
    const Vec3d to_b = ToDouble(b) - ToDouble(corner);
    constexpr double kMost = 100;
    const double height = Length(Cross(to_a, to_b));
    const double along = Dot(to_a, to_b);
    if (std::abs(along) >= kMost * height) {
      return static_cast<float>(along > 0 ? kMost : -kMost);
    }
    return static_cast<float>(along / height);
  }

  // Makes one of all entries for the same neighbor.
  void Merge(const Mesh& mesh, OperationContext& context) {
    std::size_t end = 0;
    for (std::size_t vertex = 0; vertex < size(); ++vertex) {
      constexpr std::size_t kStepsBetweenChecks = 1U << 16U;
      if (vertex % kStepsBetweenChecks == 0) {
        context.Check();
      }
      const std::span<Neighbor> all =
          std::span(neighbors_).subspan(starts_[vertex], starts_[vertex + 1] - starts_[vertex]);
      std::ranges::sort(all, {}, [](const Neighbor& n) { return std::pair(n.vertex, n.weight); });
      starts_[vertex] = end;
      double sum = 0;
      double squares = 0;
      for (std::size_t i = 0; i < all.size();) {
        const std::uint32_t other = all[i].vertex;
        double weight = 0;
        std::size_t sides = 0;
        for (; i < all.size() && all[i].vertex == other; ++i) {
          weight += all[i].weight;
          ++sides;
        }
        if (other == vertex) {
          continue;  // A triangle with two corners in the same place.
        }
        if (sides == 1) {
          is_fixed_[vertex] = 1;
        }
        // With a weight below 0, waves could grow.
        constexpr double kLeast = 0.01;
        weight = std::max(weight, kLeast);
        sum += weight;
        const Vec3d way = ToDouble(mesh.vertices()[other]) - ToDouble(mesh.vertices()[vertex]);
        squares += weight * Dot(way, way);
        neighbors_[end++] = {other, static_cast<float>(weight)};
      }
      for (std::size_t i = starts_[vertex]; i < end; ++i) {
        neighbors_[i].weight = static_cast<float>(neighbors_[i].weight / sum);
      }
      if (starts_[vertex] == end) {
        is_fixed_[vertex] = 1;
      } else {
        lengths_[vertex] = static_cast<float>(std::sqrt(squares / sum));
      }
    }
    starts_.back() = end;
  }

  void FixOthers(const Mesh& mesh, const MeshSelection& selection, OperationContext& context) {
    BudgetVector<std::uint8_t> is_chosen(mesh.triangles().size(), 0, context.memory());
    for (const std::uint32_t triangle : selection.triangles) {
      is_chosen.at(triangle) = 1;
    }
    for (std::size_t i = 0; i < is_chosen.size(); ++i) {
      if (is_chosen[i] == 0) {
        for (const std::uint32_t corner : mesh.triangles()[i]) {
          is_fixed_[joined_[corner]] = 1;
        }
      }
    }
  }

  // For corners and edges, only what is selected moves.
  void FixAllBut(const MeshSelection& selection) {
    std::ranges::fill(is_fixed_, std::uint8_t{1});
    const auto release = [this](std::uint32_t vertex) { is_fixed_[joined_.at(vertex)] = 0; };
    for (const auto& edge : selection.edges) {
      std::ranges::for_each(edge, release);
    }
    std::ranges::for_each(selection.vertices, release);
  }

  BudgetVector<std::uint32_t> joined_;
  BudgetVector<std::size_t> starts_;
  BudgetVector<Neighbor> neighbors_;
  BudgetVector<std::uint8_t> is_fixed_;
  BudgetVector<float> lengths_;
};

// The filter for each separate surface. On one with few corners, even its whole shape is only a few
// edges long, and would go. So the largest width depends on how many corners it has. With very few,
// such as a box, there is nothing to smooth, and it would only become smaller.
//
// A few edges can be a long way across large triangles beside small ones. There, a step of
// averaging goes only a part of the way, which makes the width the same as on the middle ones, in
// millimeters.
class Filters {
 public:
  Filters(const Surface& surface, double edges, OperationContext& context)
      : numbers_(surface.size(), kNone, context.memory()),
        parts_(surface.size(), 1, context.memory()) {
    BudgetVector<std::uint32_t> found(surface.size(), 0, context.memory());
    std::map<int, std::uint32_t> known;
    for (std::uint32_t first = 0; first < surface.size(); ++first) {
      if (surface.joined(first) != first || numbers_[first] != kNone) {
        continue;
      }
      context.Check();
      std::size_t count = 1;
      found[0] = first;
      numbers_[first] = 0;
      for (std::size_t i = 0; i < count; ++i) {
        for (const Neighbor& neighbor : surface.neighbors(found[i])) {
          if (numbers_[neighbor.vertex] == kNone) {
            numbers_[neighbor.vertex] = 0;
            found[count++] = neighbor.vertex;
          }
        }
      }
      // A quarter of the way around a ball with this many corners. In steps, so that there are only
      // a few different ones.
      constexpr double kPart = 0.41;
      constexpr double kStep = 0.25;
      const double own = std::min(edges, kPart * std::sqrt(static_cast<double>(count)));
      constexpr std::size_t kFewest = 24;
      const int steps = count < kFewest ? 0 : static_cast<int>(std::ceil(own / kStep));
      const auto [entry, is_new] =
          known.try_emplace(steps, static_cast<std::uint32_t>(filters_.size()));
      if (is_new) {
        filters_.emplace_back(entry->first * kStep);
        step_count_ = std::max(step_count_, filters_.back().factors().size());
      }
      double squares = 0;
      for (std::size_t i = 0; i < count; ++i) {
        const double length = surface.length(found[i]);
        squares += length * length;
      }
      const auto usual = static_cast<float>(std::sqrt(squares / static_cast<double>(count)));
      for (std::size_t i = 0; i < count; ++i) {
        numbers_[found[i]] = entry->second;
        const float length = surface.length(found[i]);
        if (length > usual) {
          parts_[found[i]] = usual / length * (usual / length);
        }
      }
    }
  }

  // Of the polynomial `n` for one that stands for all in its place.
  double factor(std::size_t vertex, std::size_t n) const {
    const std::span<const double> factors = filters_[numbers_[vertex]].factors();
    return n < factors.size() ? factors[n] : 0;
  }
  // Which part of the way to the mean of its neighbors one step goes.
  double part(std::size_t vertex) const { return parts_[vertex]; }
  // How many polynomials there are.
  std::size_t step_count() const { return step_count_; }

 private:
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

  BudgetVector<std::uint32_t> numbers_;
  BudgetVector<float> parts_;
  std::vector<Filter> filters_;
  std::size_t step_count_ = 0;
};

class Smooth : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{
        .id = "smooth",
        .version = 1,
        .name = "Smooth",
        .doing = "Smoothing",
        .settings = {{.id = "strength", .name = "Strength", .initial = 0.25}},
        .settles = false};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t vertices = mesh.vertices().size();
    const std::uint64_t triangles = mesh.triangles().size();
    return Surface::EstimateBytes(vertices, triangles) +
           vertices * (3 * sizeof(Vec3d) + 2 * sizeof(std::uint32_t) + sizeof(float)) +
           vertices * (2 * sizeof(float) + sizeof(Vec3f) + 1) +
           std::max(
               {EstimateCheck(mesh), EstimateJoining(vertices),
                triangles * sizeof(TriangleSource) + EstimateResultBytes(vertices, triangles)});
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    // Bumps of up to about half as many edges go.
    constexpr double kEdgesAtMost = 40;
    const double edges = Setting(settings, "strength") * kEdgesAtMost;
    if (edges <= 0) {
      return {};
    }
    const Surface surface(mesh, selection, context);
    constexpr double kCollected = 0.1;
    constexpr double kFiltered = 0.7;
    context.ReportProgress(kCollected);
    const BudgetVector<Vec3d> smooth =
        Filtered(mesh, surface, Filters(surface, edges, context), kCollected, kFiltered, context);
    // How much of its way each corner goes. Less where the surface would pass through itself.
    BudgetVector<float> shares(surface.size(), 1, context.memory());
    BudgetVector<Vec3f> places(surface.size(), Vec3f(), context.memory());
    std::optional<bool> had_crossings;
    constexpr int kTries = 12;
    for (int i = 0; i < kTries; ++i) {
      const double moved = Place(mesh, surface, smooth, shares, places);
      // Less than this is only rounding.
      const double size = Length(mesh.bounds().maximum - mesh.bounds().minimum);
      constexpr double kNothing = 1e-6;
      if (moved <= size * kNothing) {
        return {};
      }
      if (!GoLess(mesh, surface, places, i, had_crossings, shares, context)) {
        context.ReportProgress(1);
        return MakeResult(mesh, places, selection, moved, context);
      }
      context.ReportProgress(1 - (1 - kFiltered) / (i + 2));
    }
    return {};
  }

 private:
  static std::uint64_t EstimateCheck(const Mesh& mesh) {
    return mesh.vertices().size() * sizeof(Vec3f) + mesh.triangles().size() * sizeof(Triangle);
  }

  static BudgetVector<Vec3d> Filtered(const Mesh& mesh, const Surface& surface,
                                      const Filters& filters, double start, double end,
                                      OperationContext& context) {
    // Around the middle, so that fewer digits are lost.
    const Vec3d middle = mesh.bounds().center();
    // The last two polynomials, and the sum of all with their factors.
    BudgetVector<Vec3d> before(surface.size(), Vec3d(), context.memory());
    BudgetVector<Vec3d> now(surface.size(), Vec3d(), context.memory());
    BudgetVector<Vec3d> sum(surface.size(), Vec3d(), context.memory());
    for (std::size_t i = 0; i < surface.size(); ++i) {
      now[i] = ToDouble(mesh.vertices()[i]) - middle;
      sum[i] = surface.joined(i) == i ? now[i] * filters.factor(i, 0) : Vec3d();
    }
    for (std::size_t n = 1; n < filters.step_count(); ++n) {
      ForEachInParallel(
          surface.size(),
          [&](std::size_t i) {
            if (surface.joined(i) != i) {
              return;
            }
            Vec3d mean;
            if (surface.is_fixed(i)) {
              mean = now[i];
            } else {
              for (const Neighbor& neighbor : surface.neighbors(i)) {
                mean = mean + now[neighbor.vertex] * static_cast<double>(neighbor.weight);
              }
              mean = now[i] + (mean - now[i]) * filters.part(i);
            }
            before[i] = n == 1 ? mean : mean * 2.0 - before[i];
            sum[i] = sum[i] + before[i] * filters.factor(i, n);
          },
          [&context](double /*done*/) { context.Check(); });
      std::swap(before, now);
      context.ReportProgress(start + (end - start) * static_cast<double>(n) /
                                         static_cast<double>(filters.step_count()));
    }
    for (Vec3d& place : sum) {
      place = place + middle;
    }
    return sum;
  }

  // Returns how far the farthest corner moved.
  static double Place(const Mesh& mesh, const Surface& surface, std::span<const Vec3d> smooth,
                      std::span<const float> shares, std::span<Vec3f> places) {
    double moved = 0;
    for (std::size_t i = 0; i < surface.size(); ++i) {
      const std::uint32_t joined = surface.joined(i);
      const Vec3f& old = mesh.vertices()[i];
      if (surface.is_fixed(joined) || shares[joined] <= 0) {
        places[i] = old;
        continue;
      }
      const Vec3d way = smooth[joined] - ToDouble(old);
      places[i] = ToFloat(ToDouble(old) + way * static_cast<double>(shares[joined]));
      moved = std::max(moved, Length(ToDouble(places[i]) - ToDouble(old)));
    }
    return moved;
  }

  // Lowers the shares where the new surface isn't good. False if it is.
  static bool GoLess(const Mesh& mesh, const Surface& surface, std::span<const Vec3f> places,
                     int tries, std::optional<bool>& had_crossings, BudgetVector<float>& shares,
                     OperationContext& context) {
    BudgetVector<std::uint8_t> is_bad(surface.size(), 0, context.memory());
    const bool has_met = MarkMeeting(surface, places, is_bad, context);
    if (!MarkCrossings(mesh, surface, places, had_crossings, is_bad, context) && !has_met) {
      return false;
    }
    // Half as far a few times, and then not at all, with more around it each time.
    constexpr int kHalvings = 4;
    const bool is_last = tries >= kHalvings;
    for (std::size_t i = 0; i < surface.size(); ++i) {
      if (is_bad[i] != 0) {
        shares[i] = is_last ? 0 : shares[i] / 2;
      }
    }
    Spread(surface, is_last ? 1 << (tries - kHalvings) : 0, shares, context);
    return true;
  }

  // Marks corners that came to the same place, as can happen in very narrow triangles. Files
  // without numbers would join them.
  static bool MarkMeeting(const Surface& surface, std::span<const Vec3f> places,
                          std::span<std::uint8_t> is_bad, OperationContext& context) {
    const MemoryClaim claim(context.memory(), EstimateJoining(places.size()));
    const std::vector<std::uint32_t> joined = JoinVertices(places);
    context.Check();
    bool result = false;
    for (std::size_t i = 0; i < joined.size(); ++i) {
      if (surface.joined(i) != surface.joined(joined[i])) {
        is_bad[surface.joined(i)] = 1;
        is_bad[surface.joined(joined[i])] = 1;
        result = true;
      }
    }
    return result;
  }

  // Marks where the new surface passes through itself, though the old one didn't.
  static bool MarkCrossings(const Mesh& mesh, const Surface& surface, std::span<const Vec3f> places,
                            std::optional<bool>& had_crossings, std::span<std::uint8_t> is_bad,
                            OperationContext& context) {
    const MemoryClaim claim(context.memory(), EstimateCheck(mesh));
    const Mesh::CreateResult made = Mesh::Create(
        {places.begin(), places.end()}, {mesh.triangles().begin(), mesh.triangles().end()});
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
        boxes[i].Add(places[corner]);
      }
    }
    const BoxTree tree(boxes);
    for (const auto& line : crossings->lines) {
      Box box;
      box.Add(line[0]);
      box.Add(line[1]);
      tree.ForEachMeeting(box, [&](std::uint32_t triangle) {
        for (const std::uint32_t corner : mesh.triangles()[triangle]) {
          is_bad[surface.joined(corner)] = 1;
        }
      });
    }
    return true;
  }

  // The shares may only rise slowly from one corner to the next, or there would be a step. What is
  // 0 first grows by some rings.
  static void Spread(const Surface& surface, int rings, BudgetVector<float>& shares,
                     OperationContext& context) {
    constexpr int kSteps = 8;
    BudgetVector<float> next(shares, context.memory());
    for (int step = 0; step < rings + kSteps; ++step) {
      const float rise = step < rings ? 0.0F : 1.0F / kSteps;
      context.Check();
      for (std::size_t i = 0; i < surface.size(); ++i) {
        if (surface.joined(i) != i) {
          continue;
        }
        for (const Neighbor& neighbor : surface.neighbors(i)) {
          const float other = shares[neighbor.vertex];
          if (step >= rings || other <= 0) {
            next[i] = std::min(next[i], other + rise);
          }
        }
      }
      std::ranges::copy(next, shares.begin());
    }
  }

  static OperationResult MakeResult(const Mesh& mesh, std::span<const Vec3f> places,
                                    const MeshSelection& selection, double moved,
                                    OperationContext& context) {
    BudgetVector<TriangleSource> sources(context.memory());
    sources.reserve(mesh.triangles().size());
    for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
      sources.push_back({i, false});
    }
    std::size_t count = 0;
    for (std::size_t i = 0; i < places.size(); ++i) {
      count += places[i] != mesh.vertices()[i] ? 1U : 0U;
    }
    OperationResult result =
        MakeOperationResult(places, mesh.triangles(), sources, count, context, selection);
    result.largest_move_mm = moved;
    return result;
  }
};

}  // namespace

const MeshOperation& SmoothOperation() {
  static const Smooth operation;
  return operation;
}

}  // namespace mulciber
