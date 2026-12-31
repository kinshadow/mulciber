#include "core/geometry/crossings.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/joined_vertices.h"

namespace mulciber {
namespace {

using Line = std::array<Vec3f, 2>;

// Finds pairs of faces whose boxes meet.
class FacePairs {
 public:
  FacePairs(std::span<const Vec3f> vertices, std::span<const Triangle> faces)
      : tree_(BoxesOf(vertices, faces)) {}

  // Calls `visit` with each pair once. `should_go_on` is asked now and then. False if it ended the
  // search.
  template <typename Visit, typename ShouldGoOn>
  bool ForEach(const Visit& visit, const ShouldGoOn& should_go_on) const {
    constexpr std::size_t kStepsBetweenQuestions = 4096;
    std::vector<std::pair<std::size_t, std::size_t>> rest = {{1, 1}};
    for (std::size_t step = 0; !rest.empty(); ++step) {
      if (step % kStepsBetweenQuestions == 0 && !should_go_on()) {
        return false;
      }
      const auto [a, b] = rest.back();
      rest.pop_back();
      if (a != b && !tree_.node(a).Meets(tree_.node(b))) {
        continue;
      }
      if (tree_.IsLeaf(a)) {
        VisitLeaves(a, b, visit);
      } else if (a == b) {
        rest.insert(rest.end(), {{2 * a, 2 * a}, {2 * a + 1, 2 * a + 1}, {2 * a, 2 * a + 1}});
      } else {
        // Both are on the same level.
        rest.insert(
            rest.end(),
            {{2 * a, 2 * b}, {2 * a, 2 * b + 1}, {2 * a + 1, 2 * b}, {2 * a + 1, 2 * b + 1}});
      }
    }
    return true;
  }

 private:
  static std::vector<Box> BoxesOf(std::span<const Vec3f> vertices,
                                  std::span<const Triangle> faces) {
    std::vector<Box> boxes(faces.size());
    for (std::size_t i = 0; i < faces.size(); ++i) {
      for (const std::uint32_t vertex : faces[i]) {
        boxes[i].Add(vertices[vertex]);
      }
    }
    return boxes;
  }

  template <typename Visit>
  void VisitLeaves(std::size_t a, std::size_t b, const Visit& visit) const {
    const std::span<const BoxTree::Item> a_items = tree_.Items(a);
    const std::span<const BoxTree::Item> b_items = tree_.Items(b);
    for (std::size_t i = 0; i < a_items.size(); ++i) {
      for (std::size_t j = a == b ? i + 1 : 0; j < b_items.size(); ++j) {
        if (a_items[i].box.Meets(b_items[j].box)) {
          visit(a_items[i].number, b_items[j].number);
        }
      }
    }
  }

  BoxTree tree_;
};

// Decides whether two faces cross.
class PairTest {
 public:
  PairTest(std::span<const Vec3f> vertices, std::span<const Triangle> faces, double tolerance_mm,
           bool is_inside_out)
      : vertices_(vertices),
        faces_(faces),
        tolerance_(tolerance_mm),
        outside_(is_inside_out ? -1 : 1) {}

  std::optional<Line> Cross(std::uint32_t a_number, std::uint32_t b_number) const {
    const Triangle& a_face = faces_[a_number];
    const Triangle& b_face = faces_[b_number];
    std::size_t shared = 0;
    for (const std::uint32_t vertex : a_face) {
      shared += std::ranges::find(b_face, vertex) != b_face.end() ? 1U : 0U;
    }
    if (shared >= 2) {
      return std::nullopt;  // Neighbors. They can lie on each other, but not cross.
    }
    const std::optional<Face> b = MakeFace(b_face);
    if (!b) {
      return std::nullopt;
    }
    const Corners a_corners = CornersOf(a_face);
    const Sides a_sides = SidesOf(a_face, a_corners, b_face, *b);
    if (!a_sides.IsOnBoth()) {
      return EdgeInside(a_corners, a_sides, *b);
    }
    const std::optional<Face> a = MakeFace(a_face);
    if (!a) {
      return std::nullopt;
    }
    const Sides b_sides = SidesOf(b_face, b->corners, a_face, *a);
    if (!b_sides.IsOnBoth()) {
      return EdgeInside(b->corners, b_sides, *a);
    }
    return Overlap(*a, a_sides, *b, b_sides);
  }

 private:
  using Corners = std::array<Vec3d, 3>;

  struct Face {
    Corners corners;
    Vec3d normal;  // Has length 1.
  };

  // How far the corners of a face are from the plane of another. Exactly 0 if they are on it.
  struct Sides {
    std::array<double, 3> distances = {};

    std::size_t CountOn() const {
      return static_cast<std::size_t>(std::ranges::count(distances, 0.0));
    }
    bool IsOnBoth() const {
      return std::ranges::any_of(distances, [](double d) { return d > 0; }) &&
             std::ranges::any_of(distances, [](double d) { return d < 0; });
    }
  };

  // Part of a line, as distances along it and the points there.
  struct Stretch {
    double start = std::numeric_limits<double>::infinity();
    double end = -std::numeric_limits<double>::infinity();
    Vec3d start_point;
    Vec3d end_point;

    void Add(double place, const Vec3d& point) {
      if (place < start) {
        start = place;
        start_point = point;
      }
      if (place > end) {
        end = place;
        end_point = point;
      }
    }
  };

  Corners CornersOf(const Triangle& face) const {
    return {ToDouble(vertices_[face[0]]), ToDouble(vertices_[face[1]]),
            ToDouble(vertices_[face[2]])};
  }

  // Nothing if the face is so thin that its direction means nothing. Those beside it are looked at.
  std::optional<Face> MakeFace(const Triangle& face) const {
    const Corners c = CornersOf(face);
    const Vec3d ab = c[1] - c[0];
    const Vec3d ac = c[2] - c[0];
    const Vec3d bc = c[2] - c[1];
    const Vec3d normal = mulciber::Cross(ab, ac);
    const double double_area = Length(normal);
    const double longest = std::sqrt(std::max({Dot(ab, ab), Dot(ac, ac), Dot(bc, bc)}));
    if (double_area <= longest * tolerance_) {
      return std::nullopt;
    }
    return Face{c, normal * (1 / double_area)};
  }

  Sides SidesOf(const Triangle& face, const Corners& corners, const Triangle& other_face,
                const Face& other) const {
    Sides result;
    for (std::size_t i = 0; i < 3; ++i) {
      const double distance = Dot(other.normal, corners[i] - other.corners[0]);
      const bool is_on = std::abs(distance) <= tolerance_ ||
                         std::ranges::find(other_face, face[i]) != other_face.end();
      result.distances[i] = is_on ? 0 : distance;
    }
    return result;
  }

  // For a face on one side of `other`, with an edge on it. If the face goes inward from there, it
  // is inside the solid, and so the two overlap. Going outward, they only touch.
  std::optional<Line> EdgeInside(const Corners& corners, const Sides& sides,
                                 const Face& other) const {
    if (sides.CountOn() != 2) {
      return std::nullopt;
    }
    std::size_t off = 0;
    while (sides.distances[off] == 0) {
      ++off;
    }
    if (sides.distances[off] * outside_ > 0) {
      return std::nullopt;
    }
    const Vec3d from = corners[(off + 1) % 3];
    const Vec3d along = corners[(off + 2) % 3] - from;
    // The part of the edge that is inside `other`, and not only at its edges.
    double start = 0;
    double end = 1;
    for (std::size_t i = 0; i < 3; ++i) {
      const Vec3d side = other.corners[(i + 1) % 3] - other.corners[i];
      const Vec3d inward = Normalized(mulciber::Cross(other.normal, side));
      const double depth = Dot(inward, from - other.corners[i]) - Margin();
      const double change = Dot(inward, along);
      if (change == 0) {
        if (depth < 0) {
          return std::nullopt;
        }
      } else if (change > 0) {
        start = std::max(start, -depth / change);
      } else {
        end = std::min(end, -depth / change);
      }
    }
    if ((end - start) * Length(along) <= Margin()) {
      return std::nullopt;
    }
    return Line{ToFloat(from + along * start), ToFloat(from + along * end)};
  }

  // For two faces that each have corners on both sides of the other.
  std::optional<Line> Overlap(const Face& a, const Sides& a_sides, const Face& b,
                              const Sides& b_sides) const {
    // Both meet the line in which their planes meet, but perhaps in different places.
    const Vec3d along = Normalized(mulciber::Cross(a.normal, b.normal));
    const Stretch in_a = OnPlane(a.corners, a_sides, along, a.corners[0]);
    const Stretch in_b = OnPlane(b.corners, b_sides, along, a.corners[0]);
    if (std::min(in_a.end, in_b.end) - std::max(in_a.start, in_b.start) <= Margin()) {
      return std::nullopt;
    }
    return Line{ToFloat(in_a.start > in_b.start ? in_a.start_point : in_b.start_point),
                ToFloat(in_a.end < in_b.end ? in_a.end_point : in_b.end_point)};
  }

  // Where a face meets the plane that `sides` was measured from.
  static Stretch OnPlane(const Corners& corners, const Sides& sides, const Vec3d& along,
                         const Vec3d& origin) {
    Stretch result;
    const auto add = [&](const Vec3d& point) { result.Add(Dot(along, point - origin), point); };
    for (std::size_t i = 0; i < 3; ++i) {
      const std::size_t next = (i + 1) % 3;
      const double here = sides.distances[i];
      const double there = sides.distances[next];
      if (here == 0) {
        add(corners[i]);
      } else if ((here > 0 && there < 0) || (here < 0 && there > 0)) {
        add(corners[i] + (corners[next] - corners[i]) * (here / (here - there)));
      }
    }
    return result;
  }

  // Shorter lines, and those nearer to an edge, count as touching.
  double Margin() const { return 4 * tolerance_; }

  std::span<const Vec3f> vertices_;
  std::span<const Triangle> faces_;
  double tolerance_;
  double outside_;  // 1 if faces face outward, or else -1.
};

}  // namespace

std::optional<Crossings> FindCrossings(const Mesh& mesh, const CrossingOptions& options) {
  constexpr double kRelativeTolerance = 1e-6;
  const std::span<const Vec3f> vertices = mesh.vertices();
  const std::vector<std::uint32_t> joined = JoinVertices(vertices);
  std::vector<Triangle> faces;
  faces.reserve(mesh.triangles().size());
  for (const Triangle& triangle : mesh.triangles()) {
    faces.push_back({joined[triangle[0]], joined[triangle[1]], joined[triangle[2]]});
  }

  const Bounds& bounds = mesh.bounds();
  double largest = 0;
  for (const Vec3d& corner : {bounds.minimum, bounds.maximum}) {
    largest = std::max({largest, std::abs(corner.x), std::abs(corner.y), std::abs(corner.z)});
  }
  const PairTest test(vertices, faces, largest * kRelativeTolerance, options.is_inside_out);

  Crossings result;
  const auto visit = [&](std::uint32_t a, std::uint32_t b) {
    if (const auto line = test.Cross(a, b)) {
      result.lines.push_back(*line);
      result.triangles.push_back({a, b});
    }
  };
  const auto should_go_on = [&] {
    return result.lines.size() <= options.max_lines &&
           !(options.should_stop && options.should_stop());
  };
  FacePairs(vertices, faces).ForEach(visit, should_go_on);
  if (options.should_stop && options.should_stop()) {
    return std::nullopt;
  }
  if (result.lines.size() > options.max_lines) {
    result.lines.resize(options.max_lines);
    result.triangles.resize(options.max_lines);
    result.has_more = true;
  }
  return result;
}

}  // namespace mulciber
