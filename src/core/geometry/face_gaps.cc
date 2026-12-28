#include "core/geometry/face_gaps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>

#include "core/geometry/border_loops.h"
#include "core/geometry/joined_vertices.h"

namespace mulciber {
namespace {

// How far the filling reaches into both sides, in millimeters. Far more than numbers are rounded,
// and far less than a printer can show.
constexpr double kReach = 0.002;
constexpr double kDegrees = std::numbers::pi / 180;

// A part of a surface that is flat and connected.
struct FlatFace {
  std::vector<Triangle> triangles;
  Vec3d normal;  // Outward, of length 1.
  Vec3d point;
  Bounds bounds;
  double area = 0;
};

Bounds Wider(const Bounds& bounds, double by) {
  const Vec3d margin{by, by, by};
  return {bounds.minimum - margin, bounds.maximum + margin};
}

bool Meet(const Bounds& a, const Bounds& b) {
  return a.minimum.x <= b.maximum.x && b.minimum.x <= a.maximum.x && a.minimum.y <= b.maximum.y &&
         b.minimum.y <= a.maximum.y && a.minimum.z <= b.maximum.z && b.minimum.z <= a.maximum.z;
}

class FaceFinder {
 public:
  explicit FaceFinder(const Mesh& mesh) : mesh_(mesh), joined_(JoinVertices(mesh.vertices())) {}

  // Those that come near `region` and aren't tiny.
  std::vector<FlatFace> Find(const Bounds& region) {
    for (const Triangle& triangle : mesh_.triangles()) {
      const Triangle now{joined_[triangle[0]], joined_[triangle[1]], joined_[triangle[2]]};
      const Vec3d normal = Cross(At(now[1]) - At(now[0]), At(now[2]) - At(now[0]));
      if (const double length = Length(normal); length > 0) {
        triangles_.push_back(now);
        normals_.push_back(normal * (1 / length));
        areas_.push_back(length / 2);
      }
    }
    // The triangles at each edge, by the numbers of its corners.
    std::unordered_map<std::uint64_t, std::uint32_t> beside;
    beside.reserve(triangles_.size() * 2);
    neighbors_.assign(triangles_.size(), {kNone, kNone, kNone});
    for (std::uint32_t i = 0; i < triangles_.size(); ++i) {
      for (std::uint32_t side = 0; side < 3; ++side) {
        const std::uint32_t from = triangles_[i].at(side);
        const std::uint32_t to = triangles_[i].at((side + 1) % 3);
        const std::uint64_t key = (std::uint64_t{std::min(from, to)} << 32U) | std::max(from, to);
        const auto [entry, is_new] = beside.try_emplace(key, i * 3 + side);
        if (!is_new) {
          neighbors_[i].at(side) = entry->second / 3;
          neighbors_[entry->second / 3].at(entry->second % 3) = i;
        }
      }
    }
    std::vector<FlatFace> faces;
    is_used_.assign(triangles_.size(), false);
    // From the largest triangle, whose direction is the most exact.
    std::vector<std::uint32_t> order(triangles_.size());
    std::iota(order.begin(), order.end(), 0U);
    std::ranges::stable_sort(order, std::ranges::greater(), [&](auto i) { return areas_[i]; });
    for (const std::uint32_t start : order) {
      if (is_used_[start]) {
        continue;
      }
      FlatFace face = GrowFrom(start);
      constexpr double kSmallest = 0.5;  // Square millimeters.
      if (face.area >= kSmallest && Meet(face.bounds, region)) {
        faces.push_back(std::move(face));
      }
    }
    return faces;
  }

 private:
  static constexpr std::uint32_t kNone = 0xFFFFFFFF;

  Vec3d At(std::uint32_t vertex) const { return ToDouble(mesh_.vertices()[vertex]); }

  FlatFace GrowFrom(std::uint32_t start) {
    constexpr double kFlatDegrees = 0.5;
    constexpr double kFlatMm = 0.005;
    const double least = std::cos(kFlatDegrees * kDegrees);
    FlatFace face{.triangles = {},
                  .normal = normals_[start],
                  .point = At(triangles_[start][0]),
                  .bounds = {},
                  .area = 0};
    face.bounds = {face.point, face.point};
    std::vector<std::uint32_t> open = {start};
    is_used_[start] = true;
    while (!open.empty()) {
      const std::uint32_t i = open.back();
      open.pop_back();
      face.triangles.push_back(triangles_[i]);
      face.area += areas_[i];
      for (const std::uint32_t corner : triangles_[i]) {
        face.bounds = face.bounds.MergedWith({At(corner), At(corner)});
      }
      for (const std::uint32_t next : neighbors_[i]) {
        if (next == kNone || is_used_[next] || Dot(normals_[next], face.normal) < least ||
            std::ranges::any_of(triangles_[next], [&](std::uint32_t corner) {
              return std::abs(Dot(At(corner) - face.point, face.normal)) > kFlatMm;
            })) {
          continue;
        }
        is_used_[next] = true;
        open.push_back(next);
      }
    }
    return face;
  }

  const Mesh& mesh_;
  std::vector<std::uint32_t> joined_;
  std::vector<Triangle> triangles_;  // Without those that have no area.
  std::vector<Vec3d> normals_;
  std::vector<double> areas_;
  std::vector<std::array<std::uint32_t, 3>> neighbors_;
  std::vector<bool> is_used_;
};

// The space from a little behind the face to `length` in front of it.
MeshPtr InFrontOf(const Mesh& mesh, const FlatFace& face, double length) {
  std::map<std::uint32_t, std::uint32_t> numbers;
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  // The back and the front corner of each are beside each other.
  const auto number = [&](std::uint32_t vertex) {
    const auto [entry, is_new] =
        numbers.try_emplace(vertex, static_cast<std::uint32_t>(vertices.size()));
    if (is_new) {
      const Vec3d place = ToDouble(mesh.vertices()[vertex]);
      vertices.push_back(ToFloat(place - face.normal * kReach));
      vertices.push_back(ToFloat(place + face.normal * (length + kReach)));
    }
    return entry->second;
  };
  std::map<std::array<std::uint32_t, 2>, int> edges;
  for (const Triangle& triangle : face.triangles) {
    const Triangle back{number(triangle[0]), number(triangle[1]), number(triangle[2])};
    triangles.push_back({back[0], back[2], back[1]});
    triangles.push_back({back[0] + 1, back[1] + 1, back[2] + 1});
    for (std::size_t i = 0; i < 3; ++i) {
      ++edges[{back.at(i), back.at((i + 1) % 3)}];
    }
  }
  for (const auto& [edge, count] : edges) {
    if (!edges.contains({edge[1], edge[0]})) {
      triangles.push_back({edge[0], edge[1], edge[1] + 1});
      triangles.push_back({edge[0], edge[1] + 1, edge[0] + 1});
    }
  }
  const Mesh::CreateResult result = Mesh::Create(std::move(vertices), std::move(triangles));
  const MeshPtr* created = std::get_if<MeshPtr>(&result);
  return created != nullptr ? *created : nullptr;
}

// The outlines of a flat face, as seen from in front of it.
class FaceOutlines {
 public:
  FaceOutlines(const Mesh& mesh, const FlatFace& face) : normal_(face.normal) {
    for (const BorderLoop& loop : BorderLoops(face.triangles)) {
      FaceHole outline;
      for (const std::uint32_t corner : loop.corners) {
        outline.outline.push_back(ToDouble(mesh.vertices()[corner]));
      }
      // The middle of the area, which doesn't depend on where the corners are close together.
      const Vec3d& start = outline.outline.front();
      double sum = 0;
      Vec3d weighted;
      for (std::size_t i = 1; i + 1 < outline.outline.size(); ++i) {
        const Vec3d a = outline.outline[i] - start;
        const Vec3d b = outline.outline[i + 1] - start;
        const double part = Dot(Cross(a, b), normal_) / 2;
        sum += part;
        weighted = weighted + (a + b) * (part / 3);
      }
      if (sum == 0) {
        continue;
      }
      outline.middle = start + weighted * (1 / sum);
      outline.area = std::abs(sum);
      // Around a hole, the edge goes the other way.
      (sum > 0 ? outer_ : holes_).push_back(std::move(outline));
    }
  }

  const std::vector<FaceHole>& holes() const { return holes_; }

  // Whether something in front of the face is over its material.
  bool Covers(const Vec3d& place) const {
    const auto has = [&](const FaceHole& outline) { return Contains(outline, place); };
    return std::ranges::any_of(outer_, has) && std::ranges::none_of(holes_, has);
  }

  // Seen along the normal.
  bool Contains(const FaceHole& hole, const Vec3d& place) const {
    const Vec3d x = Normalized(std::abs(normal_.x) < 0.7 ? Cross(normal_, {1, 0, 0})
                                                         : Cross(normal_, {0, 1, 0}));
    const Vec3d y = Cross(normal_, x);
    bool is_inside = false;
    for (std::size_t i = 0; i < hole.outline.size(); ++i) {
      const Vec3d a = hole.outline[i] - place;
      const Vec3d b = hole.outline[(i + 1) % hole.outline.size()] - place;
      const double a_y = Dot(a, y);
      const double b_y = Dot(b, y);
      if ((a_y > 0) != (b_y > 0) && Dot(a, x) + (Dot(b, x) - Dot(a, x)) * a_y / (a_y - b_y) > 0) {
        is_inside = !is_inside;
      }
    }
    return is_inside;
  }

 private:
  Vec3d normal_;
  std::vector<FaceHole> outer_;
  std::vector<FaceHole> holes_;
};

// Finds which holes meet when two faces are joined, and which are covered.
void AddHoles(const FaceOutlines& first, const FaceOutlines& second, const Vec3d& normal,
              FaceGaps& result) {
  std::vector<bool> is_taken(second.holes().size(), false);
  for (const FaceHole& hole : first.holes()) {
    std::optional<std::size_t> partner;
    double nearest = std::numeric_limits<double>::infinity();
    Vec3d shift;
    for (std::size_t i = 0; i < second.holes().size(); ++i) {
      const FaceHole& other = second.holes()[i];
      const auto is_in_hole = [&](const Vec3d& place) { return first.Contains(hole, place); };
      const auto is_in_other = [&](const Vec3d& place) { return second.Contains(other, place); };
      if (is_taken[i] || !(is_in_other(hole.middle) || is_in_hole(other.middle) ||
                           std::ranges::any_of(hole.outline, is_in_other) ||
                           std::ranges::any_of(other.outline, is_in_hole))) {
        continue;
      }
      const Vec3d between = hole.middle - other.middle;
      const Vec3d along = between - normal * Dot(between, normal);
      if (Length(along) < nearest) {
        nearest = Length(along);
        partner = i;
        shift = along;
      }
    }
    if (partner) {
      is_taken[*partner] = true;
      result.pairs.push_back({hole, second.holes()[*partner], shift});
    } else if (second.Covers(hole.middle)) {
      result.covered_in_first.push_back(hole);
    }
  }
  for (std::size_t i = 0; i < second.holes().size(); ++i) {
    if (!is_taken[i] && first.Covers(second.holes()[i].middle)) {
      result.covered_in_second.push_back(second.holes()[i]);
    }
  }
}

}  // namespace

std::variant<FaceGaps, SolidError> FillFaceGaps(const Mesh& first, const Mesh& second,
                                                double largest_gap, SolidProgress& progress) {
  FaceGaps result;
  const double reach = largest_gap + 2 * kReach;
  if (!Meet(Wider(first.bounds(), reach), second.bounds())) {
    return result;
  }
  const std::vector<FlatFace> first_faces = FaceFinder(first).Find(Wider(second.bounds(), reach));
  const std::vector<FlatFace> second_faces = FaceFinder(second).Find(Wider(first.bounds(), reach));
  constexpr double kLargestLeanDegrees = 5;
  const double least = std::cos(kLargestLeanDegrees * kDegrees);
  for (const FlatFace& a : first_faces) {
    for (const FlatFace& b : second_faces) {
      if (Dot(a.normal, b.normal) > -least || !Meet(Wider(a.bounds, reach), b.bounds)) {
        continue;
      }
      if (progress.is_canceled()) {
        return SolidError{.kind = SolidError::Kind::kCanceled};
      }
      const MeshPtr before_a = InFrontOf(first, a, largest_gap);
      const MeshPtr before_b = InFrontOf(second, b, largest_gap);
      if (!before_a || !before_b) {
        continue;
      }
      auto common = CombineGroups({{.added = {{.mesh = before_a, .transform = {}}}, .removed = {}},
                                   {.added = {{.mesh = before_b, .transform = {}}}, .removed = {}}},
                                  BooleanOperation::kIntersect, progress);
      if (const auto* error = std::get_if<SolidError>(&common)) {
        if (error->kind == SolidError::Kind::kNotSolid) {
          continue;  // A face that touches itself in a way that can't be filled.
        }
        return *error;
      }
      const MeshPtr filling = std::get<SolidMesh>(common).mesh;
      if (!filling) {
        continue;
      }
      // Where the faces are too far apart, the two spaces may meet between them. Where the solids
      // overlap, there is nothing to fill.
      const bool is_near = std::ranges::all_of(filling->vertices(), [&](const Vec3f& vertex) {
        const Vec3d place = ToDouble(vertex);
        // How far it is in front of one, and then of the other.
        const double gap = Dot(place - a.point, a.normal) + Dot(place - b.point, b.normal);
        return gap <= largest_gap + 2 * kReach && gap >= -kReach;
      });
      if (is_near) {
        result.fillings.push_back(filling);
        AddHoles(FaceOutlines(first, a), FaceOutlines(second, b), a.normal, result);
      }
    }
  }
  return result;
}

}  // namespace mulciber
