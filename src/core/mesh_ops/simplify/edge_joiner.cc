#include "core/mesh_ops/simplify/edge_joiner.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/geometry/joined_vertices.h"
#include "core/geometry/parallel.h"

namespace mulciber {
namespace {

// Inside large triangles, for each vertex on average.
constexpr std::size_t kMostPlaces = 2;

Vec3d NormalOf(const Facet& f) { return Cross(f[1] - f[0], f[2] - f[0]); }

double SquareTo(const Vec3d& p, const Facet& facet) {
  const Vec3d way = NearestOnFacet(p, facet) - p;
  return Dot(way, way);
}

double DistanceToLine(const Vec3d& p, const Vec3d& a, const Vec3d& b) {
  const Vec3d along = b - a;
  const double size = Dot(along, along);
  const double t = size > 0 ? std::clamp(Dot(p - a, along) / size, 0.0, 1.0) : 0;
  return Length(p - (a + along * t));
}

}  // namespace

class EdgeJoiner::Worker {
 public:
  // For the vertices of one block, or for all with kNone.
  Worker(EdgeJoiner& joiner, std::uint32_t block)
      : m_(joiner), block_(block), heap_(joiner.context_.memory()) {}

  // Takes out up to `most_removed` triangles. `look_up` is called now and then.
  template <typename LookUp>
  void Reduce(std::span<const std::uint32_t> vertices, double most_mm, std::size_t most_removed,
              const LookUp& look_up);

  // Fills `wings_` in order around the vertex. False if they aren't one fan.
  bool FindWings(std::uint32_t vertex);

  std::size_t removed() const { return removed_; }
  const std::vector<std::uint32_t>& area() const { return area_; }

 private:
  struct Candidate {
    double cost = 0;
    std::uint32_t vertex = 0;
    std::uint32_t version = 0;
  };

  // The largest is taken from a heap first, so this is turned around.
  static bool ComesLater(const Candidate& a, const Candidate& b) {
    return a.cost != b.cost ? a.cost > b.cost : a.vertex > b.vertex;
  }

  // A triangle at some vertex, with its other two corners in order.
  struct Wing {
    std::uint32_t triangle = 0;
    std::uint32_t from = 0;
    std::uint32_t to = 0;
  };

  struct Target {
    double cost = 0;
    std::uint32_t vertex = 0;
  };

  Facet FacetWith(std::uint32_t vertex, const Wing& wing) const {
    return {m_.Place(vertex), m_.Place(wing.from), m_.Place(wing.to)};
  }
  std::size_t CountTriangles(std::uint32_t vertex) const;
  void Push(std::uint32_t vertex);
  double CostOf(std::uint32_t vertex, std::uint32_t target) const;
  // Tries all neighbors. Notes what limit it would need if none is possible.
  bool TryToRemove(std::uint32_t vertex, double most_mm);
  bool FitsTogether(std::uint32_t vertex, std::uint32_t target);
  // How far the surface would be from the vertices that are gone, if that is less than `most`.
  // Otherwise something between `most` and that. Fills `new_facets_`.
  double DistanceAfter(std::uint32_t vertex, std::uint32_t target, double most);
  // Whether some neighbor lies in the same place as the vertex `place`.
  bool HasNeighborAt(std::uint32_t vertex, std::uint32_t place) const;
  // Whether a new edge from the target could lie on another between the same places. Joining
  // corners by place, as for STL files, would then make a fault.
  bool DoublesEdge(std::uint32_t target, std::uint32_t neighbor) const;
  // Whether the new facets would be no farther than that from the old surface.
  bool IsNearOld(std::uint32_t target, double most);
  void Remove(std::uint32_t vertex, std::uint32_t target);
  void NoteChange(std::uint32_t triangle) {
    constexpr std::size_t kMostNoted = 256;
    if (area_.size() < kMostNoted) {
      area_.push_back(triangle);
    }
  }
  bool IsMine(std::uint32_t vertex) const {
    return block_ == kNone || m_.blocks_[vertex] == block_;
  }

  EdgeJoiner& m_;
  std::uint32_t block_;
  BudgetVector<Candidate> heap_;
  std::size_t removed_ = 0;
  std::vector<std::uint32_t> area_;
  bool meets_other_block_ = false;
  std::uint32_t last_facet_ = 0;  // Of the old surface, where something was found last.

  // Used again and again, so that no memory has to be asked for. All of them stay small.
  std::vector<Wing> wings_;
  std::vector<Wing> sorted_;
  std::vector<Target> targets_;
  std::vector<Wing> new_wings_;
  std::vector<Facet> new_facets_;
  std::vector<std::uint32_t> neighbors_;
};

void EdgeJoiner::Quadric::AddPlane(const Vec3d& normal, const Vec3d& point, double weight) {
  const double d = -Dot(normal, point);
  const std::array<double, 4> plane = {normal.x, normal.y, normal.z, d};
  std::size_t next = 0;
  for (std::size_t i = 0; i < 4; ++i) {
    for (std::size_t k = i; k < 4; ++k) {
      values.at(next++) += weight * plane.at(i) * plane.at(k);
    }
  }
}

void EdgeJoiner::Quadric::Add(const Quadric& other) {
  for (std::size_t i = 0; i < values.size(); ++i) {
    values.at(i) += other.values.at(i);
  }
}

double EdgeJoiner::Quadric::At(const Vec3d& p) const {
  const auto& [xx, xy, xz, xd, yy, yz, yd, zz, zd, dd] = values;
  const double result = p.x * (xx * p.x + 2 * (xy * p.y + xz * p.z + xd)) +
                        p.y * (yy * p.y + 2 * (yz * p.z + yd)) + p.z * (zz * p.z + 2 * zd) + dd;
  return std::max(result, 0.0);
}

EdgeJoiner::EdgeJoiner(const Mesh& mesh, const SurfaceFinder& old,
                       std::span<const float> allowed_mm, OperationContext& context)
    : vertices_(mesh.vertices()),
      originals_(mesh.triangles()),
      old_(old),
      allowed_(allowed_mm),
      context_(context),
      middle_(mesh.bounds().center()),
      triangle_count_(mesh.triangles().size()),
      triangles_(mesh.triangles().begin(), mesh.triangles().end(), context.memory()),
      first_corner_(vertices_.size(), kNone, context.memory()),
      next_corner_(triangle_count_ * 3, kNone, context.memory()),
      inside_(context.memory()),
      inside_allowed_(context.memory()),
      first_gone_(triangle_count_, kNone, context.memory()),
      next_gone_(vertices_.size(), kNone, context.memory()),
      is_fixed_(vertices_.size(), 0, context.memory()),
      is_on_border_(vertices_.size(), 0, context.memory()),
      has_twin_(vertices_.size(), 0, context.memory()),
      border_moved_(vertices_.size(), 0, context.memory()),
      quadrics_(vertices_.size(), Quadric(), context.memory()),
      versions_(vertices_.size(), 0, context.memory()),
      needed_(vertices_.size(), 0, context.memory()),
      blocks_(vertices_.size(), 0, context.memory()) {
  for (std::size_t i = 0; i < is_fixed_.size(); ++i) {
    is_fixed_[i] = allowed_[i] == 0 ? 1 : 0;
  }
  // Backward, so that the lists are in the order of the triangles.
  for (std::uint32_t corner = static_cast<std::uint32_t>(next_corner_.size()); corner-- > 0;) {
    const std::uint32_t vertex = triangles_[corner / 3].at(corner % 3);
    next_corner_[corner] = first_corner_[vertex];
    first_corner_[vertex] = corner;
  }
  FindBorders();
  AddQuadrics();
  AddPlacesInside();
}

std::uint64_t EdgeJoiner::EstimateBytes(std::size_t vertex_count, std::size_t triangle_count) {
  constexpr std::uint64_t kForVertex =
      sizeof(std::uint32_t) * 5 + 3 + sizeof(float) * 2 + sizeof(Quadric);
  constexpr std::uint64_t kForTriangle = sizeof(Triangle) + sizeof(std::uint32_t) * 4;
  // Places inside are in lists that grow.
  constexpr std::uint64_t kForPlaces =
      3 * kMostPlaces * (sizeof(Vec3f) + sizeof(float) + sizeof(std::uint32_t));
  return vertex_count * (kForVertex + kForPlaces) + triangle_count * kForTriangle;
}

std::uint64_t EdgeJoiner::EstimateWorkBytes(std::size_t vertex_count) {
  // Out-of-date candidates are cleared when there are too many. A list grows by copying.
  constexpr std::uint64_t kCandidates = 9;
  constexpr std::uint64_t kForCandidate = 16;
  return vertex_count * kCandidates * kForCandidate;
}

void EdgeJoiner::FindBorders() {
  // Each edge at the vertex with the lower number. Balance is 0 if as many triangles use it in one
  // direction as in the other.
  struct Edge {
    std::uint32_t other = 0;
    int count = 0;
    int balance = 0;
  };
  std::vector<Edge> edges;
  for (std::uint32_t vertex = 0; vertex < vertices_.size(); ++vertex) {
    if (vertex % 4096 == 0) {
      context_.Check();
    }
    edges.clear();
    const auto add = [&](std::uint32_t other, int direction) {
      auto edge = std::ranges::find(edges, other, &Edge::other);
      if (edge == edges.end()) {
        edges.push_back({other, 0, 0});
        edge = edges.end() - 1;
      }
      ++edge->count;
      edge->balance += direction;
    };
    for (std::uint32_t c = first_corner_[vertex]; c != kNone; c = next_corner_[c]) {
      const Triangle& t = triangles_[c / 3];
      const std::uint32_t next = t.at((c % 3 + 1) % 3);
      const std::uint32_t last = t.at((c % 3 + 2) % 3);
      if (next == vertex || last == vertex || next == last) {
        is_fixed_[vertex] = 1;
        continue;
      }
      add(next, 1);
      add(last, -1);
    }
    for (const Edge& edge : edges) {
      if (edge.count == 1) {
        is_on_border_[vertex] = 1;
      } else if (edge.count != 2 || edge.balance != 0) {
        is_fixed_[vertex] = 1;
      }
    }
  }
  const MemoryClaim claim(context_.memory(), 2 * vertices_.size() * sizeof(std::uint32_t));
  const std::vector<std::uint32_t> joined = JoinVertices(vertices_);
  std::vector<std::uint32_t> first_there(vertices_.size(), kNone);
  for (std::uint32_t vertex = 0; vertex < joined.size(); ++vertex) {
    if (first_corner_[vertex] == kNone) {
      continue;
    }
    std::uint32_t& other = first_there[joined[vertex]];
    if (other == kNone) {
      other = vertex;
      continue;
    }
    has_twin_[vertex] = has_twin_[other] = 1;
    // Where two borders lie on each other, a gap would open.
    is_fixed_[vertex] |= is_on_border_[vertex];
    is_fixed_[other] |= is_on_border_[other];
  }
  // Where surfaces touch at a corner that has only one number, it is as if it had several.
  Worker worker(*this, kNone);
  for (std::uint32_t vertex = 0; vertex < vertices_.size(); ++vertex) {
    if (vertex % 4096 == 0) {
      context_.Check();
    }
    if (first_corner_[vertex] != kNone && !worker.FindWings(vertex)) {
      is_fixed_[vertex] = has_twin_[vertex] = 1;
    }
  }
}

void EdgeJoiner::AddQuadrics() {
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    if (i % 4096 == 0) {
      context_.Check();
    }
    const Triangle& t = triangles_[i];
    const Facet facet = {Place(t[0]), Place(t[1]), Place(t[2])};
    const Vec3d normal = NormalOf(facet);
    const double size = Length(normal);
    edge_length_ += Length(facet[1] - facet[0]) / static_cast<double>(triangles_.size());
    if (size == 0) {
      continue;
    }
    const Vec3d direction = normal * (1 / size);
    for (const std::uint32_t corner : t) {
      quadrics_[corner].AddPlane(direction, facet[0], size);
    }
    for (std::size_t k = 0; k < 3; ++k) {
      const std::uint32_t from = t.at(k);
      const std::uint32_t to = t.at((k + 1) % 3);
      if ((is_on_border_[from] & is_on_border_[to]) == 0) {
        continue;
      }
      // Upright on the border, so that it keeps its shape. Some edges inside get one too, which
      // does no harm.
      const Vec3d along = facet.at((k + 1) % 3) - facet.at(k);
      const double length = Length(along);
      if (length > 0) {
        const Vec3d side = Cross(along * (1 / length), direction);
        quadrics_[from].AddPlane(side, facet.at(k), length * length);
        quadrics_[to].AddPlane(side, facet.at(k), length * length);
      }
    }
  }
}

void EdgeJoiner::AddPlacesInside() {
  constexpr double kLarge = 3;  // Times the usual length of an edge.
  constexpr double kMostSteps = 8;
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    if (i % 4096 == 0) {
      context_.Check();
    }
    const Triangle& t = triangles_[i];
    const Vec3d a = Place(t[0]);
    const Vec3d ab = Place(t[1]) - a;
    const Vec3d ac = Place(t[2]) - a;
    const double longest = std::max({Length(ab), Length(ac), Length(ac - ab)});
    if (longest <= kLarge * edge_length_) {
      continue;
    }
    const float allowed = std::min({allowed_[t[0]], allowed_[t[1]], allowed_[t[2]]});
    const int steps =
        static_cast<int>(std::clamp(longest / (kLarge * edge_length_), 2.0, kMostSteps));
    for (int j = 0; j <= steps; ++j) {
      for (int k = 0; j + k <= steps; ++k) {
        if (j == steps || k == steps || j + k == 0) {
          continue;  // A corner.
        }
        // The triangle on the other side of an edge has the same places.
        if ((k == 0 && t[0] > t[1]) || (j + k == steps && t[1] > t[2]) || (j == 0 && t[2] > t[0])) {
          continue;
        }
        if (inside_.size() >= kMostPlaces * vertices_.size()) {
          return;  // As many as there is memory for. What is missed is found when measuring.
        }
        inside_.push_back(ToFloat(a + ab * (static_cast<double>(j) / steps) +
                                  ac * (static_cast<double>(k) / steps)));
        inside_allowed_.push_back(allowed);
        next_gone_.push_back(first_gone_[i]);
        first_gone_[i] = static_cast<std::uint32_t>(next_gone_.size() - 1);
      }
    }
  }
}

bool EdgeJoiner::Worker::FindWings(std::uint32_t vertex) {
  wings_.clear();
  for (std::uint32_t* link = &m_.first_corner_[vertex]; *link != kNone;) {
    const std::uint32_t corner = *link;
    const Triangle& t = m_.triangles_[corner / 3];
    if (t[0] == kNone) {
      *link = m_.next_corner_[corner];
      continue;
    }
    const std::uint32_t k = corner % 3;
    wings_.push_back({corner / 3, t.at((k + 1) % 3), t.at((k + 2) % 3)});
    link = &m_.next_corner_[corner];
  }
  if (wings_.empty()) {
    return false;
  }
  // The first one of a fan with a border is the one that no other ends at.
  std::size_t start = 0;
  if (m_.is_on_border_[vertex] != 0) {
    for (std::size_t i = 0; i < wings_.size(); ++i) {
      if (std::ranges::find(wings_, wings_[i].from, &Wing::to) == wings_.end()) {
        start = i;
        break;
      }
    }
  }
  sorted_.clear();
  sorted_.push_back(wings_[start]);
  while (sorted_.size() < wings_.size()) {
    const auto next = std::ranges::find(wings_, sorted_.back().to, &Wing::from);
    if (next == wings_.end() || next->from == sorted_.front().from) {
      return false;
    }
    sorted_.push_back(*next);
  }
  std::swap(wings_, sorted_);
  return (wings_.back().to == wings_.front().from) == (m_.is_on_border_[vertex] == 0);
}

std::size_t EdgeJoiner::Worker::CountTriangles(std::uint32_t vertex) const {
  std::size_t count = 0;
  for (std::uint32_t c = m_.first_corner_[vertex]; c != kNone; c = m_.next_corner_[c]) {
    count += m_.triangles_[c / 3][0] != kNone ? 1U : 0U;
  }
  return count;
}

double EdgeJoiner::Worker::CostOf(std::uint32_t vertex, std::uint32_t target) const {
  // Decides where the surface is flat, so that no long and thin triangles are made for nothing.
  constexpr double kForLength = 1e-6;
  const Vec3d place = m_.Place(target);
  const Vec3d way = place - m_.Place(vertex);
  const double square = Dot(way, way);
  return m_.quadrics_[vertex].At(place) + m_.quadrics_[target].At(place) +
         kForLength * square * square;
}

void EdgeJoiner::Worker::Push(std::uint32_t vertex) {
  double best = kNever;
  for (std::uint32_t c = m_.first_corner_[vertex]; c != kNone; c = m_.next_corner_[c]) {
    const Triangle& t = m_.triangles_[c / 3];
    if (t[0] != kNone) {
      const std::uint32_t k = c % 3;
      best = std::min(best, CostOf(vertex, t.at((k + 1) % 3)));
      if (m_.is_on_border_[vertex] != 0) {
        best = std::min(best, CostOf(vertex, t.at((k + 2) % 3)));
      }
    }
  }
  if (best < kNever) {
    heap_.push_back({best, vertex, m_.versions_[vertex]});
    std::ranges::push_heap(heap_, ComesLater);
  }
}

bool EdgeJoiner::Worker::FitsTogether(std::uint32_t vertex, std::uint32_t target) {
  meets_other_block_ = false;
  const bool has_border = m_.is_on_border_[vertex] != 0;
  const std::uint32_t first = wings_.front().from;
  const std::uint32_t last = wings_.back().to;
  if (has_border && target != first && target != last) {
    return false;
  }
  // The only corners that both may have as neighbors are those of the triangles that go.
  std::size_t shared = 0;
  neighbors_.clear();
  for (const Wing& wing : wings_) {
    neighbors_.push_back(wing.from);
    shared += wing.from == target || wing.to == target ? 1U : 0U;
  }
  if (has_border) {
    neighbors_.push_back(last);
  }
  std::size_t common = 0;
  std::size_t around = 0;
  for (std::uint32_t c = m_.first_corner_[target]; c != kNone; c = m_.next_corner_[c]) {
    const Triangle& t = m_.triangles_[c / 3];
    if (t[0] == kNone) {
      continue;
    }
    ++around;
    for (const std::uint32_t corner : t) {
      if (corner == target || corner == vertex) {
        continue;
      }
      if (!IsMine(corner)) {
        meets_other_block_ = true;
        return false;
      }
      const auto neighbor = std::ranges::find(neighbors_, corner);
      if (neighbor != neighbors_.end()) {
        *neighbor = kNone;  // Counted only once.
        ++common;
      }
    }
  }
  if (std::ranges::any_of(neighbors_, [&](std::uint32_t neighbor) {
        return neighbor != kNone && neighbor != target && DoublesEdge(target, neighbor);
      })) {
    return false;
  }
  constexpr std::size_t kMostAround = 48;
  if (common != shared || around + wings_.size() > kMostAround || wings_.size() <= shared) {
    return false;
  }
  for (const Wing& wing : wings_) {
    if (wing.from != target && wing.to != target) {
      continue;
    }
    const std::uint32_t beside = wing.from == target ? wing.to : wing.from;
    if (CountTriangles(beside) <= (m_.is_on_border_[beside] != 0 ? 1U : 3U)) {
      return false;
    }
  }
  return true;
}

bool EdgeJoiner::Worker::HasNeighborAt(std::uint32_t vertex, std::uint32_t place) const {
  for (std::uint32_t c = m_.first_corner_[vertex]; c != kNone; c = m_.next_corner_[c]) {
    const Triangle& t = m_.triangles_[c / 3];
    if (t[0] != kNone && std::ranges::any_of(t, [&](std::uint32_t corner) {
          return corner != place && m_.vertices_[corner] == m_.vertices_[place];
        })) {
      return true;
    }
  }
  return false;
}

bool EdgeJoiner::Worker::DoublesEdge(std::uint32_t target, std::uint32_t neighbor) const {
  const bool target_is_shared = m_.has_twin_[target] != 0;
  const bool neighbor_is_shared = m_.has_twin_[neighbor] != 0;
  if (target_is_shared && neighbor_is_shared) {
    return true;  // Or it could be. Another thread may be there.
  }
  if (neighbor_is_shared) {
    return HasNeighborAt(target, neighbor) || std::ranges::any_of(wings_, [&](const Wing& wing) {
             return (wing.from != neighbor && m_.vertices_[wing.from] == m_.vertices_[neighbor]) ||
                    (wing.to != neighbor && m_.vertices_[wing.to] == m_.vertices_[neighbor]);
           });
  }
  return target_is_shared && HasNeighborAt(neighbor, target);
}

double EdgeJoiner::Worker::DistanceAfter(std::uint32_t vertex, std::uint32_t target, double most) {
  new_wings_.clear();
  new_facets_.clear();
  for (const Wing& wing : wings_) {
    if (wing.from == target || wing.to == target) {
      continue;
    }
    const Vec3d before = NormalOf(FacetWith(vertex, wing));
    const Facet facet = FacetWith(target, wing);
    const Vec3d after = NormalOf(facet);
    const double size = Length(after);
    // Neither too thin to have a direction, nor turned far.
    constexpr double kThinnest = 1e-5;
    constexpr double kMostTurned = 0.2;
    const Vec3d a = facet[1] - facet[0];
    const Vec3d b = facet[2] - facet[0];
    const Vec3d c = facet[2] - facet[1];
    if (size <= kThinnest * std::max({Dot(a, a), Dot(b, b), Dot(c, c)}) ||
        Dot(before, after) < kMostTurned * Length(before) * size) {
      return kNever;
    }
    new_wings_.push_back(wing);
    new_facets_.push_back(facet);
  }
  double farthest = 0;
  if (m_.is_on_border_[vertex] != 0) {
    const std::uint32_t last = wings_.back().to;
    farthest = DistanceToLine(m_.Place(vertex), m_.Place(last), m_.Place(wings_.front().from)) +
               std::max(m_.border_moved_[last], m_.border_moved_[vertex]);
    if (farthest > most) {
      return farthest;
    }
  }
  double square = farthest * farthest;
  const double most_square = most * most;
  const auto look = [&](std::uint32_t gone) {
    const Vec3d place = m_.GonePlace(gone);
    double nearest = kNever;
    for (const Facet& facet : new_facets_) {
      nearest = std::min(nearest, SquareTo(place, facet));
      if (nearest <= square) {
        return;
      }
    }
    // Places inside are farther apart than corners, and between them it can be a little farther.
    constexpr double kBetween = 1.3 * 1.3;
    square = gone < m_.vertices_.size() ? nearest : std::max(square, nearest * kBetween);
    if (nearest > m_.AllowedAt(gone) * m_.AllowedAt(gone)) {
      square = kNever;
    }
  };
  look(vertex);
  for (std::size_t i = 0; i < wings_.size() && square <= most_square; ++i) {
    for (std::uint32_t gone = m_.first_gone_[wings_[i].triangle];
         gone != kNone && square <= most_square; gone = m_.next_gone_[gone]) {
      look(gone);
    }
  }
  if (square > most_square) {
    return std::sqrt(square);
  }
  // How much farther isn't known.
  constexpr double kMore = 1.001;
  return IsNearOld(target, most) ? std::sqrt(square) : most * kMore;
}

bool EdgeJoiner::Worker::IsNearOld(std::uint32_t target, double most) {
  const Vec3d corner = ToDouble(m_.vertices_[target]);
  const auto is_allowed = [&](std::uint32_t facet, double distance) {
    return std::ranges::all_of(m_.originals_[facet], [&](std::uint32_t vertex) {
      return distance <= m_.allowed_[vertex];
    });
  };
  const auto is_near = [&](const Vec3d& place) {
    // Something between two places can be a little farther.
    constexpr double kBetween = 1.3;
    const double reach = most / kBetween;
    // The next place is mostly near the same one.
    const auto found = m_.old_.FindWithin(place, reach, last_facet_);
    if (!found) {
      return false;
    }
    last_facet_ = *found;
    if (is_allowed(*found, reach)) {
      return true;
    }
    const NearestPlace nearest = m_.old_.NearestTo(place);
    return is_allowed(nearest.facet, nearest.distance);
  };
  for (const Wing& wing : new_wings_) {
    // More places on those that stand for many.
    std::size_t gone_count = 0;
    constexpr std::size_t kMostGone = 256;
    for (std::uint32_t gone = m_.first_gone_[wing.triangle];
         gone != kNone && gone_count < kMostGone; gone = m_.next_gone_[gone]) {
      ++gone_count;
    }
    const int steps = 2 + static_cast<int>(std::sqrt(static_cast<double>(gone_count)) / 2);
    const Vec3d to_first = ToDouble(m_.vertices_[wing.from]) - corner;
    const Vec3d along = to_first * (1.0 / steps);
    const Vec3d across = (ToDouble(m_.vertices_[wing.to]) - corner) * (1.0 / steps);
    if (!is_near(corner + (along + across) * (steps / 3.0))) {
      return false;
    }
    for (int i = 1; i < steps; ++i) {
      for (int k = 1; i + k < steps; ++k) {
        if (!is_near(corner + along * i + across * k)) {
          return false;
        }
      }
    }
    // Of the sides, only one, since the next triangle has the other. The third isn't new.
    constexpr double kMostOnSide = 24;
    const int places =
        1 + static_cast<int>(std::min(1.5 * Length(to_first) / m_.edge_length_, kMostOnSide));
    for (int i = 1; i <= places; ++i) {
      if (!is_near(corner + to_first * (static_cast<double>(i) / (places + 1)))) {
        return false;
      }
    }
  }
  return true;
}

void EdgeJoiner::Worker::Remove(std::uint32_t vertex, std::uint32_t target) {
  if (m_.is_on_border_[vertex] != 0) {
    const std::uint32_t last = wings_.back().to;
    m_.border_moved_[last] = static_cast<float>(
        DistanceToLine(m_.Place(vertex), m_.Place(last), m_.Place(wings_.front().from)) +
        std::max(m_.border_moved_[last], m_.border_moved_[vertex]));
  }
  // What is gone goes to the nearest of the new triangles.
  const auto place = [&](std::uint32_t gone) {
    const Vec3d p = m_.GonePlace(gone);
    double best = kNever;
    std::uint32_t triangle = new_wings_.front().triangle;
    for (std::size_t i = 0; i < new_facets_.size(); ++i) {
      const double square = SquareTo(p, new_facets_[i]);
      if (square < best) {
        best = square;
        triangle = new_wings_[i].triangle;
      }
    }
    m_.next_gone_[gone] = m_.first_gone_[triangle];
    m_.first_gone_[triangle] = gone;
  };
  std::uint32_t all_gone = kNone;
  for (const Wing& wing : wings_) {
    for (std::uint32_t gone = std::exchange(m_.first_gone_[wing.triangle], kNone); gone != kNone;) {
      const std::uint32_t next = m_.next_gone_[gone];
      m_.next_gone_[gone] = all_gone;
      all_gone = gone;
      gone = next;
    }
  }
  while (all_gone != kNone) {
    const std::uint32_t next = m_.next_gone_[all_gone];
    place(all_gone);
    all_gone = next;
  }
  place(vertex);

  for (const Wing& wing : wings_) {
    Triangle& t = m_.triangles_[wing.triangle];
    if (wing.from == target || wing.to == target) {
      t = {kNone, kNone, kNone};
      ++removed_;
    } else {
      std::ranges::replace(t, vertex, target);
      NoteChange(wing.triangle);
    }
  }
  std::uint32_t* end = &m_.first_corner_[target];
  while (*end != kNone) {
    end = &m_.next_corner_[*end];
  }
  *end = std::exchange(m_.first_corner_[vertex], kNone);
  m_.quadrics_[target].Add(m_.quadrics_[vertex]);
  ++m_.versions_[vertex];
  m_.needed_[vertex] = std::numeric_limits<float>::infinity();
}

bool EdgeJoiner::Worker::TryToRemove(std::uint32_t vertex, double most_mm) {
  double needed = kNever;
  bool is_at_edge = false;
  if (FindWings(vertex)) {
    if (std::ranges::any_of(
            wings_, [&](const Wing& wing) { return !IsMine(wing.from) || !IsMine(wing.to); })) {
      return false;
    }
    targets_.clear();
    for (const Wing& wing : wings_) {
      targets_.push_back({CostOf(vertex, wing.from), wing.from});
    }
    if (m_.is_on_border_[vertex] != 0) {
      targets_.push_back({CostOf(vertex, wings_.back().to), wings_.back().to});
    }
    std::ranges::sort(targets_, [](const Target& a, const Target& b) {
      return a.cost != b.cost ? a.cost < b.cost : a.vertex < b.vertex;
    });
    for (const Target& target : targets_) {
      if (!FitsTogether(vertex, target.vertex)) {
        is_at_edge |= meets_other_block_;
        continue;
      }
      const double distance = DistanceAfter(vertex, target.vertex, most_mm);
      if (distance <= most_mm) {
        Remove(vertex, target.vertex);
        // Everything around it has changed.
        neighbors_.clear();
        for (std::uint32_t c = m_.first_corner_[target.vertex]; c != kNone;
             c = m_.next_corner_[c]) {
          if (m_.triangles_[c / 3][0] == kNone) {
            continue;
          }
          for (const std::uint32_t corner : m_.triangles_[c / 3]) {
            if (std::ranges::find(neighbors_, corner) == neighbors_.end()) {
              neighbors_.push_back(corner);
              if (m_.is_fixed_[corner] == 0) {
                ++m_.versions_[corner];
                m_.needed_[corner] = 0;
                Push(corner);
              }
            }
          }
        }
        return true;
      }
      needed = std::min(needed, distance);
    }
  }
  m_.needed_[vertex] = is_at_edge ? 0 : static_cast<float>(needed);
  return false;
}

template <typename LookUp>
void EdgeJoiner::Worker::Reduce(std::span<const std::uint32_t> vertices, double most_mm,
                                std::size_t most_removed, const LookUp& look_up) {
  for (const std::uint32_t vertex : vertices) {
    if (m_.is_fixed_[vertex] == 0 && m_.needed_[vertex] <= most_mm) {
      Push(vertex);
    }
  }
  for (std::size_t i = 1; !heap_.empty() && removed_ < most_removed; ++i) {
    if (i % 256 == 0) {
      look_up();
    }
    std::ranges::pop_heap(heap_, ComesLater);
    const Candidate next = heap_.back();
    heap_.pop_back();
    if (next.version == m_.versions_[next.vertex]) {
      TryToRemove(next.vertex, most_mm);
    }
    constexpr std::size_t kMostCandidates = 3;
    constexpr std::size_t kFew = 1024;
    if (heap_.size() > kMostCandidates * vertices.size() + kFew) {
      std::erase_if(heap_, [&](const Candidate& c) { return c.version != m_.versions_[c.vertex]; });
      std::ranges::make_heap(heap_, ComesLater);
    }
  }
}

void EdgeJoiner::ReduceBlocks(double most_mm, std::size_t target, double share) {
  BudgetVector<std::uint32_t> order(context_.memory());
  for (std::uint32_t vertex = 0; vertex < vertices_.size(); ++vertex) {
    if (first_corner_[vertex] != kNone) {
      order.push_back(vertex);
    }
  }
  constexpr std::size_t kMostInBlock = 8192;
  if (order.size() < 2 * kMostInBlock) {
    return;
  }
  struct Range {
    std::size_t start = 0;
    std::size_t end = 0;
    std::size_t size() const { return end - start; }
  };
  std::vector<Range> blocks;
  std::vector<Range> waiting = {{0, order.size()}};
  while (!waiting.empty()) {
    context_.Check();
    const Range range = waiting.back();
    waiting.pop_back();
    if (range.size() <= kMostInBlock) {
      for (std::size_t i = range.start; i < range.end; ++i) {
        blocks_[order[i]] = static_cast<std::uint32_t>(blocks.size());
      }
      blocks.push_back(range);
      continue;
    }
    const auto own = std::span(order).subspan(range.start, range.size());
    Box box;
    for (const std::uint32_t vertex : own) {
      box.Add(vertices_[vertex]);
    }
    std::size_t axis = 0;
    for (std::size_t i = 1; i < 3; ++i) {
      if (box.maximum.at(i) - box.minimum.at(i) > box.maximum.at(axis) - box.minimum.at(axis)) {
        axis = i;
      }
    }
    // By number too, so that the same ones are on each side with every standard library.
    const auto key = [&](std::uint32_t vertex) {
      const Vec3f& p = vertices_[vertex];
      return std::pair(axis == 0 ? p.x : axis == 1 ? p.y : p.z, vertex);
    };
    const double part = range.size() > 4 * kMostInBlock ? share : 0.5;
    const auto middle = static_cast<std::size_t>(part * static_cast<double>(range.size()));
    std::ranges::nth_element(own, own.begin() + static_cast<std::ptrdiff_t>(middle), {}, key);
    waiting.push_back({range.start, range.start + middle});
    waiting.push_back({range.start + middle, range.end});
  }
  for (const Range& range : blocks) {
    std::ranges::sort(std::span(order).subspan(range.start, range.size()));
  }

  // A little is left for the rest, which can then choose where it does the least harm.
  constexpr double kPart = 0.9;
  const double part = target == 0 ? 1
                                  : kPart * static_cast<double>(triangle_count_ - target) /
                                        static_cast<double>(triangle_count_);
  std::vector<std::size_t> removed(blocks.size());
  std::vector<std::vector<std::uint32_t>> areas(blocks.size());
  ForEachInParallel(
      blocks.size(),
      [&](std::size_t i) {
        Worker worker(*this, static_cast<std::uint32_t>(i));
        const auto own = std::span(order).subspan(blocks[i].start, blocks[i].size());
        // Of a closed surface. There are about twice as many triangles as vertices.
        const auto most =
            target == 0 ? std::numeric_limits<std::size_t>::max()
                        : static_cast<std::size_t>(part * 2 * static_cast<double>(own.size()));
        worker.Reduce(own, most_mm, most, [] {});
        removed[i] = worker.removed();
        areas[i] = worker.area();
      },
      [&](double /*fraction*/) { context_.Check(); });
  for (std::size_t i = 0; i < blocks.size(); ++i) {
    triangle_count_ -= removed[i];
    area_.insert(area_.end(), areas[i].begin(), areas[i].end());
  }
  ReportAreas();
}

void EdgeJoiner::ReportAreas() {
  if (!area_.empty()) {
    context_.ReportArea(area_);
    area_.clear();
  }
}

void EdgeJoiner::Reduce(double most_mm, std::size_t target, double start, double end) {
  const std::size_t count_before = triangle_count_;
  const auto report = [&](std::size_t count) {
    // As if nearly all of them could go. Mostly it ends before that.
    const auto part = static_cast<double>(count_before - count) /
                      static_cast<double>(std::max<std::size_t>(count_before - target, 1));
    context_.ReportProgress(start + (end - start) * std::clamp(part, 0.0, 1.0));
  };
  // The rest, at the borders of all of them, is done on one thread.
  for (const double share : {0.5, 0.4, 0.6, 0.45, 0.55, 0.35}) {
    const std::size_t before = triangle_count_;
    ReduceBlocks(most_mm, target, share);
    report(triangle_count_);
    constexpr std::size_t kFewer = 100;
    if (before - triangle_count_ < before / kFewer) {
      break;
    }
  }
  BudgetVector<std::uint32_t> left(context_.memory());
  for (std::uint32_t vertex = 0; vertex < vertices_.size(); ++vertex) {
    if (first_corner_[vertex] != kNone) {
      left.push_back(vertex);
    }
  }
  if (triangle_count_ > target) {
    Worker worker(*this, kNone);
    worker.Reduce(left, most_mm, triangle_count_ - target, [&] {
      context_.Check();
      report(triangle_count_ - worker.removed());
    });
    triangle_count_ -= worker.removed();
    area_ = worker.area();
    ReportAreas();
  }
}

void EdgeJoiner::Finish(BudgetVector<Triangle>& triangles,
                        BudgetVector<TriangleSource>& sources) const {
  triangles.reserve(triangle_count_);
  sources.reserve(triangle_count_);
  for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
    if (triangles_[i][0] != kNone) {
      triangles.push_back(triangles_[i]);
      sources.push_back({i, triangles_[i] != originals_[i]});
    }
  }
}

}  // namespace mulciber
