#include "core/mesh_ops/fill_holes/curved_patch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mulciber {
namespace {

// More would take too long to even out.
constexpr double kMostVertices = 4'000;

// The filling with numbers of its own: first its vertices, then those of the triangles beside it.
class Patch {
 public:
  Patch(std::span<const Vec3f> vertices, std::span<const Triangle> filling,
        std::span<const Triangle> beside, OperationContext& context)
      : context_(context) {
    std::unordered_map<std::uint32_t, std::uint32_t> numbers;
    const auto number = [&](std::uint32_t vertex) {
      const auto [found, is_new] =
          numbers.try_emplace(vertex, static_cast<std::uint32_t>(places_.size()));
      if (is_new) {
        places_.push_back(ToDouble(vertices[vertex]));
        old_numbers_.push_back(vertex);
      }
      return found->second;
    };
    for (const Triangle& t : filling) {
      triangles_.push_back({number(t[0]), number(t[1]), number(t[2])});
    }
    outline_count_ = static_cast<std::uint32_t>(places_.size());
    for (const Triangle& t : beside) {
      beside_.push_back({number(t[0]), number(t[1]), number(t[2])});
    }
    old_count_ = static_cast<std::uint32_t>(places_.size());
    for (const Triangle& t : beside_) {
      for (std::size_t i = 0; i < 3; ++i) {
        taken_.push_back(EdgeOf(t.at(i), t.at((i + 1) % 3)));
      }
    }
    std::ranges::sort(taken_);
  }

  // Divides long edges and exchanges others until the triangles are even.
  void Refine(double size) {
    double area = 0;
    for (const Triangle& t : triangles_) {
      area += AreaOf(t);
    }
    size = std::max(size, std::sqrt(area * 1.2 / kMostVertices));
    constexpr double kTooLong = 1.4;
    constexpr int kMostPasses = 40;
    for (int pass = 0; pass < kMostPasses; ++pass) {
      context_.Check();
      const bool has_divided = DivideLongEdges(size * kTooLong);
      ExchangeEdges();
      if (!has_divided) {
        break;
      }
    }
  }

  // Moves the new vertices to where the surface bends the least in all, together with what is
  // around it.
  void EvenOut() {
    if (places_.size() == old_count_) {
      return;
    }
    // How the triangles hang together depends on their shape, which changes a bit each time.
    constexpr int kRounds = 4;
    for (int round = 0; round < kRounds; ++round) {
      const std::vector<Vec3d> before = places_;
      Weigh();
      Solve();
      if (!IsNearby(before)) {
        places_ = before;
        return;
      }
    }
  }

  void Store(BudgetVector<Vec3f>& vertices, BudgetVector<Triangle>& triangles,
             std::size_t first) const {
    const auto first_new = static_cast<std::uint32_t>(vertices.size());
    for (std::size_t i = old_count_; i < places_.size(); ++i) {
      vertices.push_back(ToFloat(places_[i]));
    }
    triangles.resize(first);
    for (const Triangle& t : triangles_) {
      Triangle& stored = triangles.emplace_back();
      for (std::size_t i = 0; i < 3; ++i) {
        stored.at(i) =
            t.at(i) < old_count_ ? old_numbers_[t.at(i)] : first_new + (t.at(i) - old_count_);
      }
    }
  }

 private:
  using Edge = std::array<std::uint32_t, 2>;
  // An edge between two triangles of the filling.
  struct Inner {
    Edge edge = {};
    std::uint32_t first = 0;
    std::uint32_t second = 0;
  };

  static Edge EdgeOf(std::uint32_t a, std::uint32_t b) { return {std::min(a, b), std::max(a, b)}; }

  double AreaOf(const Triangle& t) const {
    return Length(Cross(places_[t[1]] - places_[t[0]], places_[t[2]] - places_[t[0]])) / 2;
  }
  double LengthOf(const Edge& edge) const { return Length(places_[edge[1]] - places_[edge[0]]); }

  // Sorted by their vertices. `all` gets every edge of the filling.
  std::vector<Inner> InnerEdges(std::vector<Edge>* all = nullptr) const {
    std::vector<std::pair<Edge, std::uint32_t>> sides;
    sides.reserve(triangles_.size() * 3);
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      for (std::size_t k = 0; k < 3; ++k) {
        sides.emplace_back(EdgeOf(triangles_[i].at(k), triangles_[i].at((k + 1) % 3)), i);
      }
    }
    std::ranges::sort(sides);
    std::vector<Inner> result;
    for (std::size_t i = 0; i < sides.size(); ++i) {
      if (all != nullptr && (i == 0 || sides[i].first != sides[i - 1].first)) {
        all->push_back(sides[i].first);
      }
      if (i + 1 < sides.size() && sides[i].first == sides[i + 1].first) {
        result.push_back({sides[i].first, sides[i].second, sides[i + 1].second});
      }
    }
    return result;
  }

  // The corner that isn't on the edge.
  static std::size_t TipOf(const Triangle& t, const Edge& edge) {
    std::size_t tip = 0;
    while (t.at(tip) == edge[0] || t.at(tip) == edge[1]) {
      ++tip;
    }
    return tip;
  }

  bool DivideLongEdges(double longest) {
    std::vector<Inner> edges = InnerEdges();
    std::erase_if(edges, [&](const Inner& inner) { return LengthOf(inner.edge) <= longest; });
    std::ranges::stable_sort(edges, std::ranges::greater(),
                             [this](const Inner& inner) { return LengthOf(inner.edge); });
    std::vector<std::uint8_t> is_done(triangles_.size(), 0);
    bool has_divided = false;
    for (const Inner& inner : edges) {
      if (is_done[inner.first] != 0 || is_done[inner.second] != 0) {
        continue;
      }
      const auto middle = static_cast<std::uint32_t>(places_.size());
      places_.push_back((places_[inner.edge[0]] + places_[inner.edge[1]]) * 0.5);
      for (const std::uint32_t triangle : {inner.first, inner.second}) {
        is_done[triangle] = 1;
        const Triangle old = triangles_[triangle];
        const std::size_t tip = TipOf(old, inner.edge);
        const std::uint32_t from = old.at((tip + 1) % 3);
        const std::uint32_t to = old.at((tip + 2) % 3);
        triangles_[triangle] = {old.at(tip), from, middle};
        triangles_.push_back({old.at(tip), middle, to});
      }
      has_divided = true;
    }
    return has_divided;
  }

  // The angle at a corner.
  double AngleAt(const Triangle& t, std::size_t corner) const {
    const Vec3d a = places_[t.at((corner + 1) % 3)] - places_[t.at(corner)];
    const Vec3d b = places_[t.at((corner + 2) % 3)] - places_[t.at(corner)];
    return std::atan2(Length(Cross(a, b)), Dot(a, b));
  }

  // Two triangles get their other diagonal if that makes their smallest angle larger.
  void ExchangeEdges() {
    constexpr int kMostPasses = 20;
    for (int pass = 0; pass < kMostPasses; ++pass) {
      std::vector<Edge> all;
      const std::vector<Inner> edges = InnerEdges(&all);
      std::vector<std::uint8_t> is_done(triangles_.size(), 0);
      std::vector<Edge> added;
      for (const Inner& inner : edges) {
        if (is_done[inner.first] != 0 || is_done[inner.second] != 0) {
          continue;
        }
        const Triangle& first = triangles_[inner.first];
        const Triangle& second = triangles_[inner.second];
        const std::size_t tip = TipOf(first, inner.edge);
        const std::size_t other_tip = TipOf(second, inner.edge);
        constexpr double kHalfTurn = 3.14159265358979;
        if (AngleAt(first, tip) + AngleAt(second, other_tip) <= kHalfTurn + 1e-6) {
          continue;
        }
        const Edge diagonal = EdgeOf(first.at(tip), second.at(other_tip));
        if (diagonal[0] == diagonal[1] || std::ranges::binary_search(all, diagonal) ||
            std::ranges::binary_search(taken_, diagonal) ||
            std::ranges::find(added, diagonal) != added.end()) {
          continue;
        }
        const std::uint32_t from = first.at((tip + 1) % 3);
        const std::uint32_t to = first.at((tip + 2) % 3);
        const Triangle one = {first.at(tip), from, second.at(other_tip)};
        const Triangle two = {first.at(tip), second.at(other_tip), to};
        const Vec3d normal = NormalOf(first) + NormalOf(second);
        if (Dot(NormalOf(one), normal) <= 0 || Dot(NormalOf(two), normal) <= 0) {
          continue;  // They would lie on each other.
        }
        is_done[inner.first] = 1;
        is_done[inner.second] = 1;
        triangles_[inner.first] = one;
        triangles_[inner.second] = two;
        added.push_back(diagonal);
      }
      if (added.empty()) {
        break;
      }
    }
  }

  Vec3d NormalOf(const Triangle& t) const {
    return Cross(places_[t[1]] - places_[t[0]], places_[t[2]] - places_[t[0]]);
  }

  // Of the vertices of the filling, how much each neighbor counts for how the surface bends there.
  struct Neighbor {
    std::uint32_t vertex = 0;
    double weight = 0;
  };

  bool IsOfFilling(std::uint32_t vertex) const {
    return vertex < outline_count_ || vertex >= old_count_;
  }

  void Weigh() {
    std::vector<std::vector<Neighbor>> lists(places_.size());
    areas_.assign(places_.size(), 0);
    const auto add = [&](std::uint32_t a, std::uint32_t b, double weight) {
      if (!IsOfFilling(a)) {
        return;
      }
      const auto found = std::ranges::find(lists[a], b, &Neighbor::vertex);
      if (found == lists[a].end()) {
        lists[a].push_back({b, weight});
      } else {
        found->weight += weight;
      }
    };
    for (const auto* list : {&triangles_, &beside_}) {
      for (const Triangle& t : *list) {
        const double area = AreaOf(t);
        for (std::size_t i = 0; i < 3; ++i) {
          areas_[t.at(i)] += area / 3;
          // Half the cotangent of the angle across. Those of slivers would drown all others.
          constexpr double kMostWeight = 10;
          const Vec3d a = places_[t.at((i + 1) % 3)] - places_[t.at(i)];
          const Vec3d b = places_[t.at((i + 2) % 3)] - places_[t.at(i)];
          const double height = Length(Cross(a, b));
          const double weight =
              height > 0 ? std::clamp(Dot(a, b) / height / 2, -kMostWeight, kMostWeight) : 0;
          add(t.at((i + 1) % 3), t.at((i + 2) % 3), weight);
          add(t.at((i + 2) % 3), t.at((i + 1) % 3), weight);
        }
      }
    }
    neighbors_.clear();
    starts_.assign(1, 0);
    sums_.assign(places_.size(), 0);
    double least = 0;
    for (const double area : areas_) {
      least = std::max(least, area);
    }
    for (std::size_t i = 0; i < places_.size(); ++i) {
      for (const Neighbor& neighbor : lists[i]) {
        neighbors_.push_back(neighbor);
        sums_[i] += neighbor.weight;
      }
      starts_.push_back(neighbors_.size());
      areas_[i] = std::max(areas_[i], least * 1e-6);
    }
  }

  std::span<const Neighbor> NeighborsOf(std::size_t vertex) const {
    return std::span(neighbors_).subspan(starts_[vertex], starts_[vertex + 1] - starts_[vertex]);
  }

  // How the sum of all bending changes with each new vertex, if the vertices are at `places`.
  std::vector<Vec3d> Slope(const std::vector<Vec3d>& places) const {
    std::vector<Vec3d> result(places.size());
    for (std::uint32_t i = 0; i < places.size(); ++i) {
      if (!IsOfFilling(i)) {
        continue;
      }
      Vec3d bend = places[i] * -sums_[i];
      for (const Neighbor& neighbor : NeighborsOf(i)) {
        bend = bend + places[neighbor.vertex] * neighbor.weight;
      }
      bend = bend * (1 / areas_[i]);
      result[i] = result[i] - bend * sums_[i];
      for (const Neighbor& neighbor : NeighborsOf(i)) {
        result[neighbor.vertex] = result[neighbor.vertex] + bend * neighbor.weight;
      }
    }
    std::fill(result.begin(), result.begin() + old_count_, Vec3d{});
    return result;
  }

  // Conjugate gradients.
  void Solve() {
    const std::size_t size = places_.size();
    std::vector<double> scales(size, 0);
    for (std::uint32_t i = 0; i < size; ++i) {
      if (IsOfFilling(i)) {
        scales[i] += sums_[i] * sums_[i] / areas_[i];
        for (const Neighbor& neighbor : NeighborsOf(i)) {
          scales[neighbor.vertex] += neighbor.weight * neighbor.weight / areas_[i];
        }
      }
    }
    const auto product = [size, this](const std::vector<Vec3d>& a, const std::vector<Vec3d>& b) {
      double sum = 0;
      for (std::size_t i = old_count_; i < size; ++i) {
        sum += Dot(a[i], b[i]);
      }
      return sum;
    };
    const auto scaled = [&](const std::vector<Vec3d>& a) {
      std::vector<Vec3d> result(size);
      for (std::size_t i = old_count_; i < size; ++i) {
        result[i] = scales[i] > 0 ? a[i] * (1 / scales[i]) : Vec3d{};
      }
      return result;
    };
    std::vector<Vec3d> rest = Slope(places_);
    for (Vec3d& value : rest) {
      value = value * -1;
    }
    std::vector<Vec3d> step = scaled(rest);
    double size_now = product(rest, step);
    const double size_first = size_now;
    constexpr double kEnough = 1e-10;  // Of the square.
    constexpr int kMostSteps = 20'000;
    for (int i = 0; i < kMostSteps && size_now > size_first * kEnough; ++i) {
      if (i % 16 == 0) {
        context_.Check();
      }
      const std::vector<Vec3d> change = Slope(step);
      const double bend = product(step, change);
      if (!(bend > 0)) {
        break;
      }
      const double length = size_now / bend;
      for (std::size_t k = old_count_; k < size; ++k) {
        places_[k] = places_[k] + step[k] * length;
        rest[k] = rest[k] - change[k] * length;
      }
      const std::vector<Vec3d> next = scaled(rest);
      const double size_next = product(rest, next);
      for (std::size_t k = old_count_; k < size; ++k) {
        step[k] = next[k] + step[k] * (size_next / size_now);
      }
      size_now = size_next;
    }
  }

  // Slivers beside the hole can send it anywhere.
  bool IsNearby(const std::vector<Vec3d>& before) const {
    Bounds bounds{places_.front(), places_.front()};
    for (std::uint32_t i = 0; i < outline_count_; ++i) {
      bounds = bounds.MergedWith({places_[i], places_[i]});
    }
    const double most = Length(bounds.size());
    for (std::size_t i = old_count_; i < places_.size(); ++i) {
      if (!(Length(places_[i] - before[i]) <= most)) {
        return false;
      }
    }
    return true;
  }

  OperationContext& context_;
  std::vector<Vec3d> places_;
  std::vector<std::uint32_t> old_numbers_;
  std::vector<Triangle> triangles_;
  std::vector<Triangle> beside_;
  std::vector<Edge> taken_;          // The edges of the triangles beside. Sorted.
  std::uint32_t outline_count_ = 0;  // These don't move.
  std::uint32_t old_count_ = 0;      // Nor do these. New ones come after them.
  std::vector<Neighbor> neighbors_;  // Of all vertices, one after the other.
  std::vector<std::size_t> starts_;  // For each vertex.
  std::vector<double> sums_;         // Of the weights.
  std::vector<double> areas_;
};

}  // namespace

void MakeCurved(BudgetVector<Vec3f>& vertices, BudgetVector<Triangle>& triangles, std::size_t first,
                std::span<const Triangle> beside, double size, OperationContext& context) {
  constexpr std::uint64_t kBytesForVertex = 1'000;  // Measured, with all lists.
  const MemoryClaim claim(
      context.memory(),
      (static_cast<std::uint64_t>(kMostVertices) * 2 + beside.size()) * kBytesForVertex);
  Patch patch(vertices, std::span(triangles).subspan(first), beside, context);
  patch.Refine(size);
  patch.EvenOut();
  patch.Store(vertices, triangles, first);
}

}  // namespace mulciber
