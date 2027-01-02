#include "core/geometry/sharp_edges.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "core/geometry/boolean.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/sides.h"

namespace mulciber {
namespace {

// What files with few digits can be off. Much less than can be printed.
constexpr double kRoughMm = 2e-4;

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

}  // namespace

double DistanceToLine(const Vec3d& place, const Vec3d& a, const Vec3d& b) {
  const Vec3d way = b - a;
  const double length = Dot(way, way);
  const double part = length > 0 ? std::clamp(Dot(place - a, way) / length, 0.0, 1.0) : 0;
  return Length(place - (a + way * part));
}

std::optional<SharpEdges> SharpEdges::Find(const MeshPtr& mesh, const Matrix4& to_world,
                                           MemoryBudget& memory) {
  const std::optional<double> volume = SolidVolume(*mesh);
  if (!volume || *volume == 0 || !to_world.Inverse()) {
    return std::nullopt;
  }
  SharpEdges result;
  result.mesh_ = mesh;
  result.to_world_ = to_world;
  for (const std::size_t row : {0U, 1U, 2U}) {
    result.to_world_.at(row, 3) = 0;
  }
  double size = 0;
  result.places_.reserve(mesh->vertices().size());
  for (const Vec3f& vertex : mesh->vertices()) {
    const Vec3d place = result.to_world_.TransformPoint(ToDouble(vertex));
    size = std::max({size, std::abs(place.x), std::abs(place.y), std::abs(place.z)});
    result.places_.push_back(place);
  }
  result.rounding_mm_ = size * 2e-6;
  const Vec3d x = to_world.TransformVector({1, 0, 0});
  const Vec3d y = to_world.TransformVector({0, 1, 0});
  const Vec3d z = to_world.TransformVector({0, 0, 1});
  const bool is_turned = (Dot(Cross(x, y), z) < 0) != (*volume < 0);
  std::vector<std::uint32_t> all(mesh->triangles().size());
  for (std::uint32_t i = 0; i < all.size(); ++i) {
    all[i] = i;
  }
  const std::vector<std::uint32_t> numbers = NumbersForEdges(*mesh, all);
  result.triangles_.reserve(all.size());
  result.normals_.reserve(all.size());
  for (Triangle t : mesh->triangles()) {
    if (is_turned) {
      std::swap(t[1], t[2]);
    }
    for (std::uint32_t& corner : t) {
      corner = numbers[corner];
    }
    if (t[0] == t[1] || t[1] == t[2] || t[2] == t[0]) {
      return std::nullopt;
    }
    const Vec3d& a = result.places_[t[0]];
    const Vec3d normal = Cross(result.places_[t[1]] - a, result.places_[t[2]] - a);
    const double length = Length(normal);
    result.normals_.push_back(length > 0 ? normal * (1 / length) : Vec3d());
    result.triangles_.push_back(t);
  }
  const auto across = SideTable(result.triangles_, result.places_.size(), memory).Across(memory);
  if (std::ranges::any_of(across, [](Side side) { return side >= kManySides; })) {
    return std::nullopt;
  }
  result.flat_faces_ = FindFlatFaces(result.places_, result.triangles_, result.normals_, across,
                                     std::max(result.rounding_mm_, kRoughMm));
  result.JoinThinFaces(across);
  result.FindEdges(across);
  result.FindSurfaces(across);
  return result;
}

// Triangles that cuts leave behind can be so thin that rounding turns them anywhere. They become
// part of a larger face beside them.
void SharpEdges::JoinThinFaces(std::span<const Side> across) {
  const double thin = std::max(10 * rounding_mm_, 0.002);
  // Those with larger triangles have lower numbers.
  std::vector<std::uint32_t> joins(flat_faces_.members.size());
  for (std::uint32_t face = 0; face < joins.size(); ++face) {
    joins[face] = face;
    const Triangle& t = triangles_[flat_faces_.largest[face]];
    const Vec3d a = places_[t[1]] - places_[t[0]];
    const Vec3d b = places_[t[2]] - places_[t[1]];
    const Vec3d c = places_[t[0]] - places_[t[2]];
    if (Length(Cross(a, b)) > thin * std::max({Length(a), Length(b), Length(c)})) {
      continue;
    }
    for (const std::uint32_t member : flat_faces_.members[face]) {
      for (Side side = member * 3; side < member * 3 + 3; ++side) {
        joins[face] = std::min(joins[face], flat_faces_.numbers[across[side] / 3]);
      }
    }
    joins[face] = joins[joins[face]];
  }
  for (std::uint32_t& number : flat_faces_.numbers) {
    number = joins[number];
  }
}

void SharpEdges::FindEdges(std::span<const Side> across) {
  for (Side side = 0; side < across.size(); ++side) {
    const Side other = across[side];
    const std::uint32_t left = side / 3;
    const std::uint32_t right = other / 3;
    if (other < side || flat_faces_.numbers[left] == flat_faces_.numbers[right]) {
      continue;
    }
    const Vec3d& a = NormalOf(left);
    const Vec3d& b = NormalOf(right);
    const double degrees = std::atan2(Length(Cross(a, b)), Dot(a, b)) * 180 / std::numbers::pi;
    if (degrees < kLeastDegrees) {
      continue;
    }
    const std::uint32_t from = SideStart(triangles_, side);
    const std::uint32_t to = SideEnd(triangles_, side);
    // Into the left surface, from the edge.
    const Vec3d way = Cross(a, places_[to] - places_[from]);
    edges_.push_back({.ends = {from, to},
                      .left = left,
                      .right = right,
                      .bend_degrees = degrees,
                      .is_inner = Dot(way, b) > 0});
  }
  starts_.assign(places_.size() + 1, 0);
  for (const SharpEdge& edge : edges_) {
    for (const std::uint32_t end : edge.ends) {
      ++starts_[end + 1];
    }
  }
  for (std::size_t i = 1; i < starts_.size(); ++i) {
    starts_[i] += starts_[i - 1];
  }
  edges_at_.resize(edges_.size() * 2);
  std::vector<std::uint32_t> next(starts_.begin(), starts_.end() - 1);
  for (std::uint32_t i = 0; i < edges_.size(); ++i) {
    for (const std::uint32_t end : edges_[i].ends) {
      edges_at_[next[end]++] = i;
    }
  }
}

void SharpEdges::FindSurfaces(std::span<const Side> across) {
  std::vector<std::uint8_t> is_sharp(across.size());
  for (const SharpEdge& edge : edges_) {
    for (Side side = edge.left * 3; side < edge.left * 3 + 3; ++side) {
      if (SideStart(triangles_, side) == edge.ends[0] &&
          SideEnd(triangles_, side) == edge.ends[1]) {
        is_sharp[side] = is_sharp[across[side]] = 1;
      }
    }
  }
  surfaces_.assign(triangles_.size(), kNone);
  std::uint32_t count = 0;
  std::vector<std::uint32_t> waiting;
  for (std::uint32_t first = 0; first < triangles_.size(); ++first) {
    if (surfaces_[first] != kNone) {
      continue;
    }
    surfaces_[first] = count;
    waiting = {first};
    while (!waiting.empty()) {
      const std::uint32_t here = waiting.back();
      waiting.pop_back();
      for (Side side = here * 3; side < here * 3 + 3; ++side) {
        const std::uint32_t next = across[side] / 3;
        if (is_sharp[side] == 0 && surfaces_[next] == kNone) {
          surfaces_[next] = count;
          waiting.push_back(next);
        }
      }
    }
    ++count;
  }
}

std::optional<std::uint32_t> SharpEdges::NearestTo(std::size_t triangle, const Vec3d& place,
                                                   double reach_mm) const {
  if (triangle >= triangles_.size()) {
    return std::nullopt;
  }
  const std::uint32_t surface = surfaces_[triangle];
  std::optional<std::uint32_t> result;
  double nearest = reach_mm;
  for (std::uint32_t i = 0; i < edges_.size(); ++i) {
    const SharpEdge& edge = edges_[i];
    if (surfaces_[edge.left] != surface && surfaces_[edge.right] != surface) {
      continue;
    }
    const double distance = DistanceToLine(place, places_[edge.ends[0]], places_[edge.ends[1]]);
    if (distance <= nearest) {
      nearest = distance;
      result = i;
    }
  }
  return result;
}

std::vector<std::uint32_t> SharpEdges::LineOf(std::uint32_t edge) const {
  std::vector<std::uint32_t> result = {edge};
  constexpr double kStraight = 0.77;  // About 40 degrees.
  for (const std::size_t way : {1U, 0U}) {
    std::uint32_t here = edge;
    std::uint32_t end = edges_[edge].ends.at(way);
    while (true) {
      const auto other_end = [&](std::uint32_t i) {
        return edges_[i].ends[0] == end ? edges_[i].ends[1] : edges_[i].ends[0];
      };
      const Vec3d direction = places_[end] - places_[other_end(here)];
      std::uint32_t next = kNone;
      double best = kStraight;
      for (const std::uint32_t i : EdgesAt(end)) {
        if (i == here || edges_[i].is_inner != edges_[edge].is_inner) {
          continue;
        }
        const Vec3d on = places_[other_end(i)] - places_[end];
        const double along = Dot(direction, on) / (Length(direction) * Length(on));
        if (along > best) {
          best = along;
          next = i;
        }
      }
      if (next == kNone || std::ranges::find(result, next) != result.end()) {
        break;
      }
      result.push_back(next);
      end = other_end(next);
      here = next;
    }
  }
  std::ranges::sort(result);
  return result;
}

std::vector<std::uint32_t> SharpEdges::AroundSurfaceOf(std::size_t triangle) const {
  std::vector<std::uint32_t> result;
  if (triangle >= triangles_.size()) {
    return result;
  }
  const std::uint32_t face = FlatFaceOf(static_cast<std::uint32_t>(triangle));
  bool is_beside = false;
  for (std::uint32_t i = 0; i < edges_.size(); ++i) {
    const SharpEdge& edge = edges_[i];
    if ((surfaces_[edge.left] == surfaces_[triangle]) !=
        (surfaces_[edge.right] == surfaces_[triangle])) {
      result.push_back(i);
      is_beside = is_beside || FlatFaceOf(edge.left) == face || FlatFaceOf(edge.right) == face;
    }
  }
  if (!is_beside) {
    result.clear();
  }
  return result;
}

}  // namespace mulciber
