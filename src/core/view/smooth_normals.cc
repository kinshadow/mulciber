#include "core/view/smooth_normals.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <numeric>
#include <span>

#include "core/geometry/joined_vertices.h"

namespace mulciber {
namespace {

constexpr double kPackedMiddle = 127;
constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

Vec3d Unpack(const PackedNormal& normal) {
  if (normal[3] == 0) {
    return {};
  }
  return {(normal[0] - kPackedMiddle) / kPackedMiddle, (normal[1] - kPackedMiddle) / kPackedMiddle,
          (normal[2] - kPackedMiddle) / kPackedMiddle};
}

double AngleBetween(const Vec3d& a, const Vec3d& b) {
  return std::atan2(Length(Cross(a, b)), Dot(a, b));
}

// Finds the directions around one vertex at a time.
class NormalFinder {
 public:
  explicit NormalFinder(const Mesh& mesh) : mesh_(mesh), joined_(JoinVertices(mesh.vertices())) {
    across_.reserve(mesh.triangles().size());
    for (const Triangle& triangle : mesh.triangles()) {
      const Vec3d a = PlaceOf(triangle[0]);
      const Vec3d across = Cross(PlaceOf(triangle[1]) - a, PlaceOf(triangle[2]) - a);
      across_.push_back({static_cast<float>(across.x), static_cast<float>(across.y),
                         static_cast<float>(across.z)});
    }
  }

  SmoothNormals Find() {
    SmoothNormals result(mesh_.triangles().size());
    // The corners at each place, one place after the other.
    std::vector<std::uint32_t> starts(joined_.size() + 1);
    for (const Triangle& triangle : mesh_.triangles()) {
      for (const std::uint32_t vertex : triangle) {
        ++starts[joined_[vertex] + 1];
      }
    }
    std::partial_sum(starts.begin(), starts.end(), starts.begin());
    std::vector<std::uint32_t> next(starts.begin(), starts.end() - 1);
    std::vector<Corner> corners(mesh_.triangles().size() * 3);
    for (std::size_t i = 0; i < mesh_.triangles().size(); ++i) {
      for (std::uint32_t side = 0; side < 3; ++side) {
        const std::uint32_t vertex = joined_[mesh_.triangles()[i].at(side)];
        corners[next[vertex]++] = {static_cast<std::uint32_t>(i), side};
      }
    }
    for (std::size_t i = 0; i + 1 < starts.size(); ++i) {
      if (starts[i] != starts[i + 1]) {
        FindAround(std::span(corners).subspan(starts[i], starts[i + 1] - starts[i]), result);
      }
    }
    return result;
  }

 private:
  struct Corner {
    std::uint32_t triangle;
    std::uint32_t side;
  };
  // An edge that starts at the vertex.
  struct Spoke {
    std::uint32_t end;
    std::uint32_t corner;
  };

  Vec3d PlaceOf(std::uint32_t vertex) const { return ToDouble(mesh_.vertices()[vertex]); }

  bool IsSmooth(std::uint32_t first, std::uint32_t second) const {
    static const double least_cosine =
        std::cos(kSharpestSmoothBend * std::numbers::pi / 180) - 1e-4;
    const Vec3d a = ToDouble(across_[first]);
    const Vec3d b = ToDouble(across_[second]);
    const double lengths = Length(a) * Length(b);
    return lengths > 0 && Dot(a, b) >= least_cosine * lengths;
  }

  std::uint32_t GroupOf(std::uint32_t corner) {
    while (groups_[corner] != corner) {
      groups_[corner] = groups_[groups_[corner]];
      corner = groups_[corner];
    }
    return corner;
  }

  // Corners belong together if one gets from one to the other without crossing a sharp edge.
  void FindAround(std::span<const Corner> corners, SmoothNormals& result) {
    spokes_.clear();
    groups_.resize(corners.size());
    std::iota(groups_.begin(), groups_.end(), 0U);
    sums_.assign(corners.size(), Vec3d());
    for (std::uint32_t i = 0; i < corners.size(); ++i) {
      const Triangle& triangle = mesh_.triangles()[corners[i].triangle];
      for (const std::uint32_t step : {1U, 2U}) {
        spokes_.push_back({joined_[triangle.at((corners[i].side + step) % 3)], i});
      }
    }
    std::ranges::sort(spokes_, {}, &Spoke::end);
    for (std::size_t i = 1; i < spokes_.size(); ++i) {
      const Spoke& a = spokes_[i - 1];
      const Spoke& b = spokes_[i];
      if (a.end == b.end && IsSmooth(corners[a.corner].triangle, corners[b.corner].triangle)) {
        groups_[GroupOf(a.corner)] = GroupOf(b.corner);
      }
    }
    for (std::uint32_t i = 0; i < corners.size(); ++i) {
      const Triangle& triangle = mesh_.triangles()[corners[i].triangle];
      const Vec3d place = PlaceOf(triangle.at(corners[i].side));
      const double angle = AngleBetween(PlaceOf(triangle.at((corners[i].side + 1) % 3)) - place,
                                        PlaceOf(triangle.at((corners[i].side + 2) % 3)) - place);
      // Large triangles count more, so that a flat side stays flat beside a narrow rounding.
      Vec3d& sum = sums_[GroupOf(i)];
      sum = sum + ToDouble(across_[corners[i].triangle]) * angle;
    }
    for (std::uint32_t i = 0; i < corners.size(); ++i) {
      result[corners[i].triangle].at(corners[i].side) = Pack(sums_[GroupOf(i)]);
    }
  }

  const Mesh& mesh_;
  std::vector<std::uint32_t> joined_;
  std::vector<Vec3f> across_;  // Of each triangle, as long as twice its area.
  // For the vertex at hand. Kept so that memory is used again.
  std::vector<Spoke> spokes_;
  std::vector<std::uint32_t> groups_;
  std::vector<Vec3d> sums_;
};

}  // namespace

PackedNormal Pack(const Vec3d& direction) {
  const double length = Length(direction);
  if (!(length > 0)) {
    return {};
  }
  const auto pack = [length](double value) {
    return static_cast<std::uint8_t>(std::lround(value / length * kPackedMiddle + kPackedMiddle));
  };
  return {pack(direction.x), pack(direction.y), pack(direction.z), 255};
}

SmoothNormals MakeSmoothNormals(const Mesh& mesh) { return NormalFinder(mesh).Find(); }

PackedNormal MixedNormal(const std::array<PackedNormal, 3>& corners,
                         const std::array<double, 3>& weights) {
  Vec3d sum;
  for (std::size_t i = 0; i < corners.size(); ++i) {
    sum = sum + Unpack(corners.at(i)) * weights.at(i);
  }
  return Pack(sum);
}

ShadedSurface MakeShadedSurface(const Mesh& mesh, const SmoothNormals& normals) {
  ShadedSurface result;
  result.vertices = FlatVertices(mesh);
  result.triangles.reserve(mesh.triangles().size());
  std::vector<bool> is_used(mesh.vertices().size());
  std::vector<std::uint32_t> next(mesh.vertices().size(), kNone);  // Another of the same vertex.
  for (std::size_t i = 0; i < mesh.triangles().size(); ++i) {
    Triangle triangle = mesh.triangles()[i];
    for (std::size_t side = 0; side < triangle.size(); ++side) {
      const PackedNormal& normal = normals[i].at(side);
      std::uint32_t vertex = triangle.at(side);
      if (!is_used[vertex]) {
        is_used[vertex] = true;
        result.vertices[vertex].normal = normal;
        continue;
      }
      while (result.vertices[vertex].normal != normal && next[vertex] != kNone) {
        vertex = next[vertex];
      }
      if (result.vertices[vertex].normal != normal) {
        const auto added = static_cast<std::uint32_t>(result.vertices.size());
        result.vertices.push_back({result.vertices[vertex].position, normal});
        next[vertex] = added;
        next.push_back(kNone);
        vertex = added;
      }
      triangle.at(side) = vertex;
    }
    result.triangles.push_back(triangle);
  }
  return result;
}

std::vector<ShadedVertex> FlatVertices(const Mesh& mesh) {
  std::vector<ShadedVertex> result;
  result.reserve(mesh.vertices().size());
  for (const Vec3f& position : mesh.vertices()) {
    result.push_back({position, {}});
  }
  return result;
}

}  // namespace mulciber
