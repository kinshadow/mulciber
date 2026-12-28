#include "core/geometry/join_openings.h"

#include <manifold/polygon.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iterator>
#include <limits>
#include <map>
#include <new>
#include <utility>

#include "core/geometry/bridge.h"
#include "core/geometry/crossings.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/surface_fit.h"

namespace mulciber {
namespace {

using Way = JoinedOpenings::Way;
using Edge = std::array<std::uint32_t, 2>;

// Half of the area inside, along the direction in which the surface looks out of the opening.
Vec3d OutOf(std::span<const Vec3d> outline) {
  Vec3d sum;
  for (std::size_t i = 0; i < outline.size(); ++i) {
    // From the first corner, since those far from the origin would lose precision.
    sum = sum + Cross(outline[(i + 1) % outline.size()] - outline[0], outline[i] - outline[0]);
  }
  return sum;
}

// An opening by the numbers of its corners.
struct Loop {
  std::vector<std::uint32_t> corners;
  std::vector<std::uint32_t> triangles;  // Beside the edge from each corner to the next.
};

// `triangles` have the same number for all corners at the same place.
std::vector<Loop> LoopsOf(std::span<const Triangle> triangles) {
  std::map<Edge, std::uint32_t> single;
  {
    std::vector<std::pair<Edge, std::uint32_t>> edges;
    edges.reserve(triangles.size() * 3);
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      for (std::size_t side = 0; side < 3; ++side) {
        edges.push_back({{triangles[i].at(side), triangles[i].at((side + 1) % 3)}, i});
      }
    }
    std::ranges::sort(edges);
    const auto has_other = [&](const Edge& edge) {
      const auto found =
          std::ranges::lower_bound(edges, Edge{edge[1], edge[0]}, {},
                                   [](const auto& entry) -> const Edge& { return entry.first; });
      return found != edges.end() && found->first == Edge{edge[1], edge[0]};
    };
    for (const auto& [edge, triangle] : edges) {
      if (edge[0] != edge[1] && !has_other(edge)) {
        single.try_emplace(edge, triangle);
      }
    }
  }
  std::vector<Loop> loops;
  while (!single.empty()) {
    Loop path;
    std::map<std::uint32_t, std::size_t> places;  // Of the corners in the path.
    std::uint32_t corner = single.begin()->first[0];
    for (;;) {
      if (const auto place = places.find(corner); place != places.end()) {
        // Back at a corner, so what came since then is an opening.
        const auto start = static_cast<std::ptrdiff_t>(place->second);
        Loop loop;
        loop.corners.assign(path.corners.begin() + start, path.corners.end());
        loop.triangles.assign(path.triangles.begin() + start, path.triangles.end());
        for (const std::uint32_t done : loop.corners) {
          places.erase(done);
        }
        path.corners.resize(static_cast<std::size_t>(start));
        path.triangles.resize(static_cast<std::size_t>(start));
        loops.push_back(std::move(loop));
      }
      const auto next = single.lower_bound({corner, 0});
      if (next == single.end() || next->first[0] != corner) {
        break;  // Around, or at another fault of the mesh.
      }
      places[corner] = path.corners.size();
      path.corners.push_back(corner);
      path.triangles.push_back(next->second);
      corner = next->first[1];
      single.erase(next);
    }
  }
  return loops;
}

double DistanceToEdge(const Vec3d& point, const Vec3d& from, const Vec3d& to) {
  const Vec3d along = to - from;
  const double square = Dot(along, along);
  const double part = square > 0 ? std::clamp(Dot(point - from, along) / square, 0.0, 1.0) : 0;
  return Length(from + along * part - point);
}

struct Distances {
  double least = std::numeric_limits<double>::infinity();
  double mean = 0;
};
// From the corners of one outline to the edges of another.
void Measure(std::span<const Vec3d> from, std::span<const Vec3d> to, Distances& distances) {
  double sum = 0;
  for (const Vec3d& corner : from) {
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < to.size(); ++i) {
      nearest = std::min(nearest, DistanceToEdge(corner, to[i], to[(i + 1) % to.size()]));
    }
    distances.least = std::min(distances.least, nearest);
    sum += nearest;
  }
  distances.mean += sum / static_cast<double>(from.size()) / 2;
}

double DistanceBetween(const Bounds& a, const Bounds& b) {
  const auto apart = [](double low, double high, double other_low, double other_high) {
    return std::max({0.0, low - other_high, other_low - high});
  };
  return Length({apart(a.minimum.x, a.maximum.x, b.minimum.x, b.maximum.x),
                 apart(a.minimum.y, a.maximum.y, b.minimum.y, b.maximum.y),
                 apart(a.minimum.z, a.maximum.z, b.minimum.z, b.maximum.z)});
}

Bounds BoundsOf(std::span<const Vec3d> points) {
  Bounds bounds{points.front(), points.front()};
  for (const Vec3d& point : points) {
    bounds = bounds.MergedWith({point, point});
  }
  return bounds;
}

// Thrown and caught only in this file.
class JoinFailure : public std::exception {
 public:
  explicit JoinFailure(JoinError error) : error_(error) {}
  const char* what() const noexcept override { return "joining failed"; }
  JoinError error() const { return error_; }

 private:
  JoinError error_;
};

class Joiner {
 public:
  Joiner(std::span<const MeshPtr> meshes, std::span<const OpeningPair> pairs,
         SolidProgress& progress)
      : pairs_(pairs), progress_(progress) {
    for (std::size_t i = 0; i < meshes.size(); ++i) {
      const Mesh& mesh = *meshes[i];
      const auto first = static_cast<std::uint32_t>(vertices_.size());
      const std::vector<std::uint32_t> joined = JoinVertices(mesh.vertices());
      std::ranges::transform(mesh.vertices(), std::back_inserter(vertices_), ToDouble);
      std::vector<Triangle> own;
      own.reserve(mesh.triangles().size());
      for (const Triangle& triangle : mesh.triangles()) {
        own.push_back({joined[triangle[0]] + first, joined[triangle[1]] + first,
                       joined[triangle[2]] + first});
      }
      for (Loop& loop : LoopsOf(own)) {
        for (std::uint32_t& triangle : loop.triangles) {
          triangle += static_cast<std::uint32_t>(triangles_.size());
        }
        loops_.push_back(std::move(loop));
        loop_meshes_.push_back(i);
      }
      crossings_before_ += CountCrossings(mesh);
      for (std::uint32_t t = 0; t < own.size(); ++t) {
        triangles_.push_back(own[t]);
        origins_.push_back({static_cast<std::uint32_t>(i), t});
      }
    }
    mesh_count_ = meshes.size();
  }

  JoinedOpenings Join(double largest_move) {
    std::vector<std::vector<Triangle>> bands;
    for (const OpeningPair& pair : pairs_) {
      bands.push_back(BandFor(pair));
    }
    if (std::optional<SolidMesh> moved = WithBands(bands, largest_move)) {
      const bool has_moved = has_moved_;
      return {std::move(*moved), has_moved ? Way::kMoved : Way::kBand};
    }
    if (has_moved_) {
      if (std::optional<SolidMesh> band = WithBands(bands, 0)) {
        return {std::move(*band), Way::kBand};
      }
    }
    if (std::optional<SolidMesh> step = WithSteps()) {
      return {std::move(*step), Way::kStep};
    }
    throw JoinFailure(JoinError::kCrossing);
  }

 private:
  std::size_t CountCrossings(const Mesh& mesh) const {
    CrossingOptions options;
    options.should_stop = [this] { return progress_.is_canceled(); };
    const std::optional<Crossings> found = FindCrossings(mesh, options);
    if (!found) {
      throw JoinFailure(JoinError::kCanceled);
    }
    return found->lines.size();
  }

  std::vector<Vec3d> OutlineOf(const Loop& loop) const {
    std::vector<Vec3d> outline;
    outline.reserve(loop.corners.size());
    for (const std::uint32_t corner : loop.corners) {
      outline.push_back(vertices_[corner]);
    }
    return outline;
  }

  // With the numbers of all vertices.
  std::vector<Triangle> BandFor(const OpeningPair& pair) const {
    const Loop& first = loops_.at(pair.first);
    const Loop& second = loops_.at(pair.second);
    std::optional<std::vector<Triangle>> band = BridgeOutlines(OutlineOf(first), OutlineOf(second));
    if (!band) {
      throw JoinFailure(JoinError::kTooLong);
    }
    for (Triangle& triangle : *band) {
      for (std::uint32_t& corner : triangle) {
        corner = corner < first.corners.size() ? first.corners[corner]
                                               : second.corners[corner - first.corners.size()];
      }
    }
    return std::move(*band);
  }

  // For each corner at an opening, a triangle beside it.
  std::map<std::uint32_t, std::uint32_t> TrianglesAtCorners() const {
    std::map<std::uint32_t, std::uint32_t> result;
    for (const Loop& loop : loops_) {
      for (std::size_t i = 0; i < loop.corners.size(); ++i) {
        result.try_emplace(loop.corners[i], loop.triangles[i]);
      }
    }
    return result;
  }

  // Nothing if surfaces would then cross each other.
  std::optional<SolidMesh> WithBands(const std::vector<std::vector<Triangle>>& bands,
                                     double largest_move) {
    std::vector<Vec3d> vertices = vertices_;
    std::vector<std::uint32_t> now(vertices.size());
    for (std::uint32_t i = 0; i < now.size(); ++i) {
      now[i] = i;
    }
    has_moved_ = MoveTogether(bands, largest_move, vertices, now);
    std::vector<Triangle> triangles;
    std::vector<SolidTriangle> origins;
    const auto add = [&](const Triangle& triangle, const SolidTriangle& origin) {
      const Triangle moved{now[triangle[0]], now[triangle[1]], now[triangle[2]]};
      if (moved[0] != moved[1] && moved[1] != moved[2] && moved[2] != moved[0]) {
        triangles.push_back(moved);
        origins.push_back(origin);
      }
    };
    for (std::size_t i = 0; i < triangles_.size(); ++i) {
      add(triangles_[i], origins_[i]);
    }
    const std::size_t old_count = triangles.size();
    const std::map<std::uint32_t, std::uint32_t> beside = TrianglesAtCorners();
    for (const std::vector<Triangle>& band : bands) {
      for (const Triangle& triangle : band) {
        add(triangle, origins_[beside.at(triangle[0])]);
      }
    }
    if (HasFolds(vertices, triangles, old_count)) {
      return std::nullopt;
    }
    return Checked(vertices, triangles, std::move(origins));
  }

  // Joins corners of two openings that a band connects, if both are near enough to meet halfway.
  // True if any was moved.
  static bool MoveTogether(const std::vector<std::vector<Triangle>>& bands, double largest_move,
                           std::vector<Vec3d>& vertices, std::vector<std::uint32_t>& now) {
    // What is as near as numbers in files are rounded is at the same place.
    constexpr double kSamePlace = 1e-5;
    std::vector<std::pair<double, Edge>> close_pairs;
    for (const std::vector<Triangle>& band : bands) {
      for (const Triangle& triangle : band) {
        for (std::size_t i = 0; i < 3; ++i) {
          const Edge edge{triangle.at(i), triangle.at((i + 1) % 3)};
          const double length = Length(vertices[edge[1]] - vertices[edge[0]]);
          if (length <= std::max(2 * largest_move, kSamePlace)) {
            close_pairs.push_back(
                {length, {std::min(edge[0], edge[1]), std::max(edge[0], edge[1])}});
          }
        }
      }
    }
    std::ranges::sort(close_pairs);
    // Edges along an opening are in a band once, and those across it twice.
    bool has_moved = false;
    std::vector<bool> is_taken(vertices.size(), false);
    for (std::size_t i = 0; i + 1 < close_pairs.size(); ++i) {
      const auto& [length, edge] = close_pairs[i];
      if (close_pairs[i + 1].second != edge || is_taken[edge[0]] || is_taken[edge[1]]) {
        continue;
      }
      is_taken[edge[0]] = true;
      is_taken[edge[1]] = true;
      has_moved = has_moved || length > kSamePlace;
      if (length > kSamePlace) {
        vertices[edge[0]] = (vertices[edge[0]] + vertices[edge[1]]) * 0.5;
      }
      now[edge[1]] = edge[0];
    }
    return has_moved;
  }

  // True if a new triangle lies on the back of one beside it. Those have no space between them, but
  // don't count as crossing.
  static bool HasFolds(std::span<const Vec3d> vertices, std::span<const Triangle> triangles,
                       std::size_t old_count) {
    const auto normal = [&](const Triangle& t) {
      return Cross(vertices[t[1]] - vertices[t[0]], vertices[t[2]] - vertices[t[0]]);
    };
    std::map<Edge, std::size_t> edges;
    for (std::size_t i = old_count; i < triangles.size(); ++i) {
      for (std::size_t side = 0; side < 3; ++side) {
        edges.try_emplace({triangles[i].at(side), triangles[i].at((side + 1) % 3)}, i);
      }
    }
    for (std::size_t i = 0; i < triangles.size(); ++i) {
      for (std::size_t side = 0; side < 3; ++side) {
        const auto other = edges.find({triangles[i].at((side + 1) % 3), triangles[i].at(side)});
        if (other == edges.end()) {
          continue;
        }
        const Vec3d a = normal(triangles[i]);
        const Vec3d b = normal(triangles[other->second]);
        constexpr double kNoArea = 1e-6;
        constexpr double kOpposite = -0.99999;
        const double lengths = Length(a) * Length(b);
        if (Length(a) > kNoArea && Length(b) > kNoArea && Dot(a, b) < kOpposite * lengths) {
          return true;
        }
      }
    }
    return false;
  }

  // Nothing if surfaces cross each other that didn't before, or if the paired openings aren't
  // closed.
  std::optional<SolidMesh> Checked(std::span<const Vec3d> vertices, std::span<const Triangle> all,
                                   std::vector<SolidTriangle> origins) const {
    constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> numbers(vertices.size(), kNone);
    std::vector<Vec3f> used;
    std::vector<Triangle> triangles(all.begin(), all.end());
    for (Triangle& triangle : triangles) {
      for (std::uint32_t& corner : triangle) {
        if (numbers[corner] == kNone) {
          numbers[corner] = static_cast<std::uint32_t>(used.size());
          used.push_back(ToFloat(vertices[corner]));
        }
        corner = numbers[corner];
      }
    }
    const Mesh::CreateResult created = Mesh::Create(std::move(used), std::move(triangles));
    const MeshPtr* mesh = std::get_if<MeshPtr>(&created);
    if (mesh == nullptr || !IsGood(**mesh)) {
      return std::nullopt;
    }
    return SolidMesh{*mesh, std::move(origins)};
  }

  bool IsGood(const Mesh& mesh) const {
    const MeshReport report = CheckMesh(mesh);
    return report.holes.size() == loops_.size() - 2 * pairs_.size() &&
           report.crowded_edges.empty() && report.misfacing_edges == 0 &&
           report.duplicate_faces == 0 && CountCrossings(mesh) <= crossings_before_;
  }

  // Openings of the same two meshes that end in one plane, such as both edges of the end of a tube.
  struct End {
    std::vector<OpeningPair> pairs;
    Vec3d out;  // Out of the first ones, as long as their area.
    FittedPlane plane;
  };

  std::vector<End> Ends() const {
    std::vector<End> ends;
    for (OpeningPair pair : pairs_) {
      if (loop_meshes_[pair.first] > loop_meshes_[pair.second]) {
        std::swap(pair.first, pair.second);
      }
      std::vector<Vec3d> corners = OutlineOf(loops_[pair.first]);
      const Vec3d out = OutOf(corners);
      const std::vector<Vec3d> others = OutlineOf(loops_[pair.second]);
      // Each side counts as much, whatever its number of corners.
      const std::optional<FittedPlane> one = FitPlane(corners);
      const std::optional<FittedPlane> two = FitPlane(others);
      if (!one || !two) {
        continue;
      }
      const Vec3d two_normal = Dot(one->normal, two->normal) < 0 ? two->normal * -1 : two->normal;
      const FittedPlane plane{(one->point + two->point) * 0.5,
                              Normalized(one->normal + two_normal)};
      const auto known = std::ranges::find_if(ends, [&](const End& end) {
        constexpr double kSameDirection = 0.9999;
        constexpr double kSameHeight = 0.05;
        return loop_meshes_[end.pairs.front().first] == loop_meshes_[pair.first] &&
               loop_meshes_[end.pairs.front().second] == loop_meshes_[pair.second] &&
               std::abs(Dot(end.plane.normal, plane.normal)) > kSameDirection &&
               std::abs(end.plane.DistanceTo(plane.point)) < kSameHeight;
      });
      if (known == ends.end()) {
        ends.push_back({{pair}, out, plane});
      } else {
        known->pairs.push_back(pair);
        known->out = known->out + out;
      }
    }
    return ends;
  }

  // Closes each mesh with a flat face in the plane between it and the other, and merges them.
  // Nothing if that isn't possible.
  std::optional<SolidMesh> WithSteps() const {
    if (pairs_.size() * 2 != loops_.size()) {
      return std::nullopt;  // Those that stay open can't be merged as solids.
    }
    std::vector<std::vector<Triangle>> triangles(mesh_count_);
    std::vector<std::vector<SolidTriangle>> origins(mesh_count_);
    for (std::size_t i = 0; i < triangles_.size(); ++i) {
      triangles[origins_[i].mesh].push_back(triangles_[i]);
      origins[origins_[i].mesh].push_back(origins_[i]);
    }
    std::vector<Vec3d> vertices = vertices_;
    for (const End& end : Ends()) {
      const Vec3d out =
          Dot(end.plane.normal, end.out) < 0 ? end.plane.normal * -1 : end.plane.normal;
      for (const bool is_second : {false, true}) {
        std::vector<std::size_t> loops;
        loops.reserve(end.pairs.size());
        for (const OpeningPair& pair : end.pairs) {
          loops.push_back(is_second ? pair.second : pair.first);
        }
        const std::size_t mesh = loop_meshes_[loops.front()];
        if (!CloseFlat(loops, end.plane.point, is_second ? out * -1 : out, vertices,
                       triangles[mesh], origins[mesh])) {
          return std::nullopt;
        }
      }
    }
    std::vector<SolidGroup> groups;
    groups.reserve(mesh_count_);
    for (std::size_t i = 0; i < mesh_count_; ++i) {
      std::vector<Vec3f> own;
      std::map<std::uint32_t, std::uint32_t> numbers;
      std::vector<Triangle> renumbered = triangles[i];
      for (Triangle& triangle : renumbered) {
        for (std::uint32_t& corner : triangle) {
          const auto [entry, is_new] =
              numbers.try_emplace(corner, static_cast<std::uint32_t>(own.size()));
          if (is_new) {
            own.push_back(ToFloat(vertices[corner]));
          }
          corner = entry->second;
        }
      }
      const Mesh::CreateResult mesh = Mesh::Create(std::move(own), std::move(renumbered));
      if (!std::holds_alternative<MeshPtr>(mesh)) {
        return std::nullopt;
      }
      groups.push_back({.added = {{std::get<MeshPtr>(mesh), Matrix4(), true}}, .removed = {}});
    }
    auto merged = CombineGroups(groups, BooleanOperation::kMerge, progress_);
    if (const auto* error = std::get_if<SolidError>(&merged)) {
      if (error->kind == SolidError::Kind::kCanceled) {
        throw JoinFailure(JoinError::kCanceled);
      }
      return std::nullopt;
    }
    auto& result = std::get<SolidMesh>(merged);
    if (!result.mesh || !IsGood(*result.mesh)) {
      return std::nullopt;
    }
    for (SolidTriangle& origin : result.origins) {
      origin = origins.at(origin.mesh).at(origin.triangle);
    }
    return std::move(result);
  }

  // Walls from the openings along `out` to the plane, and a flat face there.
  bool CloseFlat(std::span<const std::size_t> loops, const Vec3d& point, const Vec3d& out,
                 std::vector<Vec3d>& vertices, std::vector<Triangle>& triangles,
                 std::vector<SolidTriangle>& origins) const {
    // A little farther than the plane, so that both sides overlap and no wall is left.
    constexpr double kOverlap = 0.002;
    const Vec3d x =
        Normalized(std::abs(out.x) < 0.7 ? Cross(out, {1, 0, 0}) : Cross(out, {0, 1, 0}));
    const Vec3d y = Cross(out, x);
    manifold::PolygonsIdx polygons;
    for (const std::size_t number : loops) {
      const Loop& loop = loops_[number];
      const auto first = static_cast<std::uint32_t>(vertices.size());
      const std::size_t count = loop.corners.size();
      manifold::SimplePolygonIdx polygon;
      polygon.reserve(count);
      for (const std::uint32_t corner : loop.corners) {
        const Vec3d place = vertices_[corner];
        polygon.push_back(
            {{Dot(place - point, x), Dot(place - point, y)}, static_cast<int>(vertices.size())});
        vertices.push_back(place + out * (Dot(point - place, out) + kOverlap));
      }
      // The surface goes along its edge clockwise when seen from outside.
      std::ranges::reverse(polygon);
      polygons.push_back(std::move(polygon));
      for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t next = (i + 1) % static_cast<std::uint32_t>(count);
        triangles.push_back({loop.corners[next], loop.corners[i], first + i});
        triangles.push_back({loop.corners[next], first + i, first + next});
        origins.insert(origins.end(), 2, origins_[loop.triangles[i]]);
      }
    }
    try {
      for (const manifold::ivec3& t : manifold::TriangulateIdx(polygons)) {
        triangles.push_back({static_cast<std::uint32_t>(t.x), static_cast<std::uint32_t>(t.y),
                             static_cast<std::uint32_t>(t.z)});
        origins.push_back(origins_[loops_[loops.front()].triangles.front()]);
      }
    } catch (const std::bad_alloc&) {
      throw;
    } catch (const std::exception&) {
      return false;  // An outline crosses itself.
    }
    return true;
  }

  std::span<const OpeningPair> pairs_;
  SolidProgress& progress_;
  std::size_t mesh_count_ = 0;
  // Of all meshes, one after the other.
  std::vector<Vec3d> vertices_;
  std::vector<Triangle> triangles_;
  std::vector<SolidTriangle> origins_;
  std::vector<Loop> loops_;  // In the order of FindOpenings().
  std::vector<std::size_t> loop_meshes_;
  std::size_t crossings_before_ = 0;
  bool has_moved_ = false;
};

}  // namespace

std::vector<Opening> FindOpenings(std::span<const MeshPtr> meshes) {
  std::vector<Opening> openings;
  for (std::size_t i = 0; i < meshes.size(); ++i) {
    const Mesh& mesh = *meshes[i];
    const std::vector<std::uint32_t> joined = JoinVertices(mesh.vertices());
    std::vector<Triangle> triangles(mesh.triangles().begin(), mesh.triangles().end());
    for (Triangle& triangle : triangles) {
      for (std::uint32_t& corner : triangle) {
        corner = joined[corner];
      }
    }
    for (const Loop& loop : LoopsOf(triangles)) {
      Opening opening{.mesh = i, .outline = {}};
      for (const std::uint32_t corner : loop.corners) {
        opening.outline.push_back(ToDouble(mesh.vertices()[corner]));
      }
      openings.push_back(std::move(opening));
    }
  }
  return openings;
}

std::vector<OpeningPair> PairOpenings(std::span<const Opening> openings, double largest_gap) {
  std::vector<std::pair<double, OpeningPair>> candidates;
  std::vector<Bounds> bounds;
  std::vector<Vec3d> directions;
  for (const Opening& opening : openings) {
    bounds.push_back(BoundsOf(opening.outline));
    directions.push_back(OutOf(opening.outline));
  }
  for (std::size_t i = 0; i < openings.size(); ++i) {
    for (std::size_t j = i + 1; j < openings.size(); ++j) {
      if (openings[i].mesh == openings[j].mesh || Dot(directions[i], directions[j]) >= 0 ||
          DistanceBetween(bounds[i], bounds[j]) > largest_gap) {
        continue;
      }
      Distances distances;
      Measure(openings[i].outline, openings[j].outline, distances);
      Measure(openings[j].outline, openings[i].outline, distances);
      if (distances.least <= largest_gap) {
        candidates.push_back({distances.mean, {i, j}});
      }
    }
  }
  std::ranges::stable_sort(candidates, {}, [](const auto& candidate) { return candidate.first; });
  std::vector<OpeningPair> pairs;
  std::vector<bool> is_taken(openings.size(), false);
  for (const auto& [distance, pair] : candidates) {
    if (!is_taken[pair.first] && !is_taken[pair.second]) {
      is_taken[pair.first] = true;
      is_taken[pair.second] = true;
      pairs.push_back(pair);
    }
  }
  return pairs;
}

std::variant<JoinedOpenings, JoinError> JoinOpenings(std::span<const MeshPtr> meshes,
                                                     std::span<const OpeningPair> pairs,
                                                     double largest_move, SolidProgress& progress) {
  try {
    return Joiner(meshes, pairs, progress).Join(largest_move);
  } catch (const JoinFailure& failure) {
    return failure.error();
  } catch (const std::exception&) {
    return JoinError::kFailed;
  }
}

}  // namespace mulciber
