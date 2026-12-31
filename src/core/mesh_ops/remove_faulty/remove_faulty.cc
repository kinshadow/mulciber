#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/geometry/sides.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

bool IsFlat(std::span<const Vec3f> vertices, const Triangle& t) {
  const Vec3d a = ToDouble(vertices[t[0]]);
  return Cross(ToDouble(vertices[t[1]]) - a, ToDouble(vertices[t[2]]) - a) == Vec3d{};
}

bool HasThreeCorners(const Triangle& t) { return t[0] != t[1] && t[1] != t[2] && t[2] != t[0]; }

struct Work {
  explicit Work(MemoryBudget& budget) : triangles(budget), sources(budget) {}
  BudgetVector<Triangle> triangles;
  BudgetVector<TriangleSource> sources;
};

// A triangle without area whose middle corner lies on its longest side: the triangle beyond that
// side is divided at this corner, and the flat one goes.
class FlatRemover {
 public:
  FlatRemover(std::span<const Vec3f> vertices, Work& work, OperationContext& context)
      : vertices_(vertices),
        work_(work),
        table_(work.triangles, vertices.size(), context.memory()),
        across_(table_.Across(context.memory())),
        is_removed_(work.triangles.size(), 0, context.memory()),
        context_(context) {}

  std::size_t Remove() {
    // One that is divided can become flat itself, so this is done again.
    constexpr int kMaxPasses = 8;
    std::size_t count = 0;
    for (int pass = 0; pass < kMaxPasses; ++pass) {
      std::size_t found = 0;
      for (std::uint32_t i = 0; i < work_.triangles.size(); ++i) {
        if (i % 4096 == 0) {
          context_.Check();
        }
        if (is_removed_[i] == 0 && IsFlat(vertices_, work_.triangles[i])) {
          found += RemoveOne(i) ? 1U : 0U;
        }
      }
      count += found;
      if (found == 0) {
        break;
      }
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < work_.triangles.size(); ++i) {
      if (is_removed_[i] == 0) {
        work_.triangles[kept] = work_.triangles[i];
        work_.sources[kept++] = work_.sources[i];
      }
    }
    work_.triangles.resize(kept);
    work_.sources.resize(kept);
    return count;
  }

 private:
  Side LongestSide(std::uint32_t triangle) const {
    Side best = triangle * 3;
    double longest = -1;
    for (Side side = triangle * 3; side < triangle * 3 + 3; ++side) {
      const double length = Length(ToDouble(vertices_[SideEnd(work_.triangles, side)]) -
                                   ToDouble(vertices_[SideStart(work_.triangles, side)]));
      if (length > longest) {
        best = side;
        longest = length;
      }
    }
    return best;
  }

  void Link(Side side, Side other) {
    across_[side] = other;
    if (other != kNoSide && other != kManySides) {
      across_[other] = side;
    }
  }

  bool RemoveOne(std::uint32_t flat) {
    const Side longest = LongestSide(flat);
    const Side beyond = across_[longest];
    const Side to_middle = NextSide(longest);
    const Side from_middle = NextSide(to_middle);
    if (beyond == kNoSide) {
      // On the border of an open surface.
      is_removed_[flat] = 1;
      for (const Side side : {to_middle, from_middle}) {
        if (across_[side] < kManySides) {
          across_[across_[side]] = kNoSide;
        }
      }
      return true;
    }
    const std::uint32_t neighbor = beyond / 3;
    if (beyond == kManySides || neighbor == flat ||
        SideStart(work_.triangles, beyond) != SideEnd(work_.triangles, longest)) {
      return false;
    }
    // From p to q along the longest side, m in the middle, and d is the corner beyond.
    const std::uint32_t p = SideStart(work_.triangles, longest);
    const std::uint32_t q = SideEnd(work_.triangles, longest);
    const std::uint32_t m = SideStart(work_.triangles, from_middle);
    const std::uint32_t d = SideStart(work_.triangles, PreviousSide(beyond));
    if (d == m || !table_.Find(m, d).empty()) {
      return false;  // The new edge would have too many triangles.
    }
    const Side p_to_d = across_[NextSide(beyond)];
    const Side d_to_q = across_[PreviousSide(beyond)];
    const Side q_to_m = across_[to_middle];
    const Side m_to_p = across_[from_middle];
    const TriangleSource source{work_.sources[neighbor].triangle, true};
    work_.triangles[neighbor] = {q, m, d};
    work_.triangles[flat] = {m, p, d};
    work_.sources[neighbor] = source;
    work_.sources[flat] = source;
    Link(neighbor * 3, q_to_m);
    Link(neighbor * 3 + 1, flat * 3 + 2);
    Link(neighbor * 3 + 2, d_to_q);
    Link(flat * 3, m_to_p);
    Link(flat * 3 + 1, p_to_d);
    return true;
  }

  std::span<const Vec3f> vertices_;
  Work& work_;
  SideTable table_;
  BudgetVector<Side> across_;
  BudgetVector<std::uint8_t> is_removed_;
  OperationContext& context_;
};

// Of triangles with the same corners, one stays. If as many face one way as the other, none does,
// since they enclose nothing.
std::size_t RemoveDoubles(Work& work, OperationContext& context) {
  struct Key {
    Triangle corners;  // Sorted.
    std::uint32_t number = 0;
  };
  // True if the corners go around in the same direction as when they are sorted.
  const auto is_ordered = [](const Triangle& t) {
    const auto lowest = static_cast<std::size_t>(std::ranges::min_element(t) - t.begin());
    return t.at((lowest + 1) % 3) < t.at((lowest + 2) % 3);
  };
  BudgetVector<Key> keys(context.memory());
  keys.reserve(work.triangles.size());
  for (std::uint32_t i = 0; i < work.triangles.size(); ++i) {
    Triangle corners = work.triangles[i];
    std::ranges::sort(corners);
    keys.push_back({corners, i});
  }
  std::ranges::sort(keys, [](const Key& a, const Key& b) {
    return a.corners != b.corners ? a.corners < b.corners : a.number < b.number;
  });
  context.Check();
  std::size_t count = 0;
  for (std::size_t i = 0; i < keys.size();) {
    std::size_t end = i;
    std::ptrdiff_t balance = 0;
    while (end < keys.size() && keys[end].corners == keys[i].corners) {
      balance += is_ordered(work.triangles[keys[end++].number]) ? 1 : -1;
    }
    bool has_kept = end == i + 1;
    for (std::size_t k = i; k < end && end > i + 1; ++k) {
      Triangle& triangle = work.triangles[keys[k].number];
      if (!has_kept && balance != 0 && is_ordered(triangle) == (balance > 0)) {
        has_kept = true;
        continue;
      }
      triangle = {0, 0, 0};
      ++count;
    }
    i = end;
  }
  std::size_t kept = 0;
  for (std::size_t i = 0; i < work.triangles.size(); ++i) {
    if (HasThreeCorners(work.triangles[i])) {
      work.triangles[kept] = work.triangles[i];
      work.sources[kept++] = work.sources[i];
    }
  }
  work.triangles.resize(kept);
  work.sources.resize(kept);
  return count;
}

class RemoveFaulty : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "remove_faulty",
                                        .version = 1,
                                        .name = "Remove faulty triangles",
                                        .doing = "Removing faulty triangles",
                                        .settings = {},
                                        .needs_joined = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    return triangles * (sizeof(Triangle) + sizeof(TriangleSource) + sizeof(Side) * 3 + 1) +
           SideTable::EstimateBytes(triangles, vertices) + EstimateResultBytes(vertices, triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& /*selection*/,
                        const OperationSettings& /*settings*/,
                        OperationContext& context) const override {
    Work work(context.memory());
    work.triangles.reserve(mesh.triangles().size());
    work.sources.reserve(mesh.triangles().size());
    std::size_t fixed = 0;
    for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
      if (HasThreeCorners(mesh.triangles()[i])) {
        work.triangles.push_back(mesh.triangles()[i]);
        work.sources.push_back({i, false});
      } else {
        // The triangles beside it stay joined without it.
        ++fixed;
      }
    }
    context.ReportProgress(0.2);
    fixed += RemoveDoubles(work, context);
    context.ReportProgress(0.5);
    if (std::ranges::any_of(work.triangles, [&](const Triangle& triangle) {
          return IsFlat(mesh.vertices(), triangle);
        })) {
      fixed += FlatRemover(mesh.vertices(), work, context).Remove();
    }
    if (fixed == 0) {
      return {};
    }
    return MakeOperationResult(mesh.vertices(), work.triangles, work.sources, fixed, context);
  }
};

}  // namespace

const MeshOperation& RemoveFaultyOperation() {
  static const RemoveFaulty operation;
  return operation;
}

}  // namespace mulciber
