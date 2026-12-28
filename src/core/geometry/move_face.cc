#include "core/geometry/move_face.h"

#include <manifold/polygon.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <span>
#include <utility>

#include "core/geometry/border_loops.h"
#include "core/geometry/crossings.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/mesh_check.h"

namespace mulciber {
namespace {

using Edge = std::array<std::uint32_t, 2>;

// What is added or cut away reaches this far into what is beside it, so that no thin skin is left.
constexpr double kOverlap = 0.002;

double Determinant(const Matrix4& m) {
  return Dot(Cross(m.TransformVector({1, 0, 0}), m.TransformVector({0, 1, 0})),
             m.TransformVector({0, 0, 1}));
}

// A mesh in the world, with one number for all corners at the same place.
struct WorldMesh {
  WorldMesh(const Mesh& mesh, const Matrix4& world) : joined(JoinVertices(mesh.vertices())) {
    vertices.reserve(joined.size());
    std::ranges::transform(mesh.vertices(), std::back_inserter(vertices),
                           [&](const Vec3f& v) { return world.TransformPoint(ToDouble(v)); });
    const bool is_mirrored = Determinant(world) < 0;
    triangles.reserve(mesh.triangles().size());
    for (const Triangle& t : mesh.triangles()) {
      Triangle own{joined[t[0]], joined[t[1]], joined[t[2]]};
      if (is_mirrored) {
        std::swap(own[1], own[2]);
      }
      triangles.push_back(own);
    }
  }

  // Twice as long as the area of the triangle.
  Vec3d Across(const Triangle& t) const {
    return Cross(vertices[t[1]] - vertices[t[0]], vertices[t[2]] - vertices[t[0]]);
  }

  std::vector<std::uint32_t> joined;
  std::vector<Vec3d> vertices;
  std::vector<Triangle> triangles;
};

std::vector<std::uint32_t> FlatFaceAt(const WorldMesh& mesh, std::size_t seed) {
  constexpr double kSameDirection = 0.99996;  // Half a degree.
  constexpr double kSamePlane = 0.005;
  if (seed >= mesh.triangles.size()) {
    return {};
  }
  const Vec3d across = mesh.Across(mesh.triangles[seed]);
  if (Length(across) == 0) {
    return {};
  }
  const Vec3d normal = Normalized(across);
  const Vec3d start = mesh.vertices[mesh.triangles[seed][0]];
  const auto belongs = [&](const Triangle& t) {
    const Vec3d other = mesh.Across(t);
    const bool is_level = std::ranges::all_of(t, [&](std::uint32_t corner) {
      return std::abs(Dot(mesh.vertices[corner] - start, normal)) < kSamePlane;
    });
    // One without area has no direction.
    constexpr double kNoArea = 1e-9;
    return is_level &&
           (Length(other) < kNoArea || Dot(other, normal) > kSameDirection * Length(other));
  };
  std::map<Edge, std::uint32_t> sides;
  for (std::uint32_t i = 0; i < mesh.triangles.size(); ++i) {
    const Triangle& t = mesh.triangles[i];
    if (belongs(t)) {
      for (std::size_t side = 0; side < 3; ++side) {
        sides.try_emplace({t.at(side), t.at((side + 1) % 3)}, i);
      }
    }
  }
  std::vector<std::uint32_t> found = {static_cast<std::uint32_t>(seed)};
  std::set<std::uint32_t> seen = {found.front()};
  for (std::size_t next = 0; next < found.size(); ++next) {
    const Triangle& t = mesh.triangles[found[next]];
    for (std::size_t side = 0; side < 3; ++side) {
      const auto other = sides.find({t.at((side + 1) % 3), t.at(side)});
      if (other != sides.end() && seen.insert(other->second).second) {
        found.push_back(other->second);
      }
    }
  }
  std::ranges::sort(found);
  return found;
}

// Thrown and caught only in this file.
class MoveFailure : public std::exception {
 public:
  explicit MoveFailure(MoveFaceError error) : error_(error) {}
  const char* what() const noexcept override { return "moving a face failed"; }
  MoveFaceError error() const { return error_; }

 private:
  MoveFaceError error_;
};

// A plane beside the face.
struct SidePlane {
  Vec3d normal;
  double weight = 0;
  // Whether the material ends here, as at the edge of a box, and not goes on, as in a corner of a
  // room.
  bool is_convex = true;
};

class FaceMover {
 public:
  FaceMover(MeshPtr mesh, const Matrix4& world, std::size_t triangle, double distance,
            SolidProgress& progress)
      : mesh_(std::move(mesh)),
        world_(world),
        distance_(distance),
        progress_(progress),
        placed_(*mesh_, world) {
    face_ = FlatFaceAt(placed_, triangle);
    if (face_.empty()) {
      throw MoveFailure(MoveFaceError::kFailed);
    }
    Vec3d sum;
    std::vector<Triangle> triangles;
    for (const std::uint32_t t : face_) {
      triangles.push_back(placed_.triangles[t]);
      sum = sum + placed_.Across(placed_.triangles[t]);
    }
    normal_ = Normalized(sum);
    x_ = Normalized(std::abs(normal_.x) < 0.7 ? Cross(normal_, {1, 0, 0})
                                              : Cross(normal_, {0, 1, 0}));
    y_ = Cross(normal_, x_);
    loops_ = BorderLoops(triangles);
    FindSides();
  }

  MovedFace Move() {
    if (!CheckMesh(*mesh_).is_solid()) {
      throw MoveFailure(MoveFaceError::kNotSolid);
    }
    if (std::optional<MovedFace> moved = WithMovedCorners()) {
      return std::move(*moved);
    }
    StopIfCanceled();
    return AddedOrCut();
  }

 private:
  void StopIfCanceled() const {
    if (progress_.is_canceled()) {
      throw MoveFailure(MoveFaceError::kCanceled);
    }
  }

  void FindSides() {
    for (const BorderLoop& loop : loops_) {
      for (const std::uint32_t corner : loop.corners) {
        sides_[corner];
      }
    }
    const std::set<std::uint32_t> own(face_.begin(), face_.end());
    for (std::uint32_t i = 0; i < placed_.triangles.size(); ++i) {
      const Triangle& t = placed_.triangles[i];
      const auto is_at_border = [&](std::uint32_t corner) { return sides_.contains(corner); };
      if (std::ranges::none_of(t, is_at_border) || own.contains(i)) {
        continue;
      }
      const Vec3d across = placed_.Across(t);
      const double longest = std::max({Length(placed_.vertices[t[1]] - placed_.vertices[t[0]]),
                                       Length(placed_.vertices[t[2]] - placed_.vertices[t[1]]),
                                       Length(placed_.vertices[t[0]] - placed_.vertices[t[2]])});
      // The direction of a thin sliver is mostly rounding.
      constexpr double kThin = 1e-4;
      if (Length(across) <= kThin * longest) {
        continue;
      }
      const Vec3d normal = Normalized(across);
      const Vec3d middle =
          (placed_.vertices[t[0]] + placed_.vertices[t[1]] + placed_.vertices[t[2]]) * (1.0 / 3);
      for (std::size_t i_corner = 0; i_corner < 3; ++i_corner) {
        const auto side = sides_.find(t.at(i_corner));
        if (side == sides_.end()) {
          continue;
        }
        const Vec3d& corner = placed_.vertices[t.at(i_corner)];
        const Vec3d a = placed_.vertices[t.at((i_corner + 1) % 3)] - corner;
        const Vec3d b = placed_.vertices[t.at((i_corner + 2) % 3)] - corner;
        side->second.push_back({normal, std::atan2(Length(Cross(a, b)), Dot(a, b)),
                                Dot(middle - corner, normal_) < 0});
      }
    }
  }

  struct Slide {
    Vec3d movement;
    bool follows_all = true;  // Whether it stays in every plane around it.
    // Whether there is only one way to do that. Not in the middle of an edge.
    bool is_certain = false;
  };
  // How far a side goes into what is beside it.
  double TargetOf(const SidePlane& side, bool overlaps) const {
    if (!overlaps || side.is_convex != (distance_ < 0)) {
      return 0;
    }
    return side.is_convex ? kOverlap : -kOverlap;
  }

  // How a corner at the border moves if the face goes `distance` outward. With `overlap`, sides
  // go a little into what is beside them, where that is needed.
  Slide SlideOf(std::uint32_t corner, double distance, bool overlaps) const {
    double xx = 0;
    double xy = 0;
    double yy = 0;
    double bx = 0;
    double by = 0;
    Slide result;
    for (const SidePlane& side : sides_.at(corner)) {
      const double x = Dot(side.normal, x_);
      const double y = Dot(side.normal, y_);
      const double length = std::hypot(x, y);
      constexpr double kLeans = 0.342;  // 20 degrees from the face.
      if (length < kLeans) {
        result.follows_all = false;
        continue;
      }
      const double goal =
          (TargetOf(side, overlaps) - distance * Dot(side.normal, normal_)) / length;
      xx += side.weight * x * x / (length * length);
      xy += side.weight * x * y / (length * length);
      yy += side.weight * y * y / (length * length);
      bx += side.weight * goal * x / length;
      by += side.weight * goal * y / length;
    }
    // The shortest way that is in all planes, or nearest to that. Planes that are nearly the same
    // count as one, since where they meet is far away.
    const double middle = (xx + yy) / 2;
    const double spread = std::hypot((xx - yy) / 2, xy);
    const double large = middle + spread;
    const double small = middle - spread;
    double u = 0;
    double v = 0;
    if (large > 0) {
      const double angle = std::atan2(2 * xy, xx - yy) / 2;
      const double cosine = std::cos(angle);
      const double sine = std::sin(angle);
      const double along = (bx * cosine + by * sine) / large;
      constexpr double kSamePlane = 1e-5;
      result.is_certain = small > kSamePlane * large;
      const double beside = result.is_certain ? (by * cosine - bx * sine) / small : 0;
      u = along * cosine - beside * sine;
      v = along * sine + beside * cosine;
    }
    result.movement = normal_ * distance + x_ * u + y_ * v;
    return result;
  }

  // The same for all corners of a loop.
  std::vector<Slide> SlidesOf(const BorderLoop& loop, double distance, bool overlaps) const {
    const std::size_t count = loop.corners.size();
    std::vector<Slide> slides;
    slides.reserve(count);
    for (const std::uint32_t corner : loop.corners) {
      slides.push_back(SlideOf(corner, distance, overlaps));
    }
    // Those in the middle of an edge go along with its ends.
    const auto first = std::ranges::find(slides, true, &Slide::is_certain);
    if (first != slides.end()) {
      const auto start = static_cast<std::size_t>(first - slides.begin());
      const auto length_from = [&](std::size_t i) {
        return Length(placed_.vertices[loop.corners[(i + 1) % count]] -
                      placed_.vertices[loop.corners[i % count]]);
      };
      std::size_t from = start;
      while (from < start + count) {
        std::size_t to = from + 1;
        double length = length_from(from);
        while (!slides[to % count].is_certain) {
          length += length_from(to);
          ++to;
        }
        double done = 0;
        for (std::size_t i = from + 1; i < to; ++i) {
          done += length_from(i - 1);
          const double part = length > 0 ? done / length : 0;
          slides[i % count].movement =
              slides[from % count].movement * (1 - part) + slides[to % count].movement * part;
        }
        from = to;
      }
    }
    for (std::size_t i = 0; i < count; ++i) {
      for (const SidePlane& side : sides_.at(loop.corners[i])) {
        const double off = Dot(side.normal, slides[i].movement) - TargetOf(side, overlaps);
        constexpr double kBend = 0.01;
        constexpr double kSmallest = 1e-4;
        slides[i].follows_all &= std::abs(off) <= kBend * std::abs(distance) + kSmallest;
      }
    }
    return slides;
  }

  std::optional<MovedFace> WithMovedCorners() const {
    std::vector<Vec3d> now = placed_.vertices;
    std::set<std::uint32_t> moved;
    for (const BorderLoop& loop : loops_) {
      const std::vector<Slide> slides = SlidesOf(loop, distance_, false);
      for (std::size_t i = 0; i < slides.size(); ++i) {
        if (!slides[i].follows_all) {
          return std::nullopt;
        }
        if (moved.insert(loop.corners[i]).second) {
          now[loop.corners[i]] = now[loop.corners[i]] + slides[i].movement;
        }
      }
    }
    for (const std::uint32_t t : face_) {
      for (const std::uint32_t corner : placed_.triangles[t]) {
        if (moved.insert(corner).second) {
          now[corner] = now[corner] + normal_ * distance_;
        }
      }
    }
    // No triangle may turn over, or lose its area.
    for (const Triangle& t : placed_.triangles) {
      if (std::ranges::none_of(t, [&](std::uint32_t corner) { return moved.contains(corner); })) {
        continue;
      }
      const Vec3d before = placed_.Across(t);
      const Vec3d after = Cross(now[t[1]] - now[t[0]], now[t[2]] - now[t[0]]);
      constexpr double kNoArea = 1e-9;
      if (Length(before) > kNoArea &&
          (Length(after) < kNoArea || Dot(before, after) < 0.9 * Length(before) * Length(after))) {
        return std::nullopt;
      }
    }
    if (TouchesOtherShells(moved)) {
      return std::nullopt;
    }
    const Matrix4 back = Back();
    std::vector<Vec3f> vertices(mesh_->vertices().begin(), mesh_->vertices().end());
    for (std::size_t i = 0; i < vertices.size(); ++i) {
      if (const std::uint32_t corner = placed_.joined[i]; moved.contains(corner)) {
        vertices[i] = ToFloat(back.TransformPoint(now[corner]));
      }
    }
    const Mesh::CreateResult created =
        Mesh::Create(std::move(vertices), {mesh_->triangles().begin(), mesh_->triangles().end()});
    const MeshPtr* mesh = std::get_if<MeshPtr>(&created);
    if (mesh == nullptr || !CheckMesh(**mesh).is_solid() || HasNewCrossings(**mesh)) {
      return std::nullopt;
    }
    MovedFace result{.mesh = {*mesh, {}}, .has_same_triangles = true};
    result.mesh.origins.reserve(placed_.triangles.size());
    for (std::uint32_t i = 0; i < placed_.triangles.size(); ++i) {
      result.mesh.origins.push_back({0, i});
    }
    return result;
  }

  Matrix4 Back() const {
    const std::optional<Matrix4> back = world_.Inverse();
    if (!back) {
      throw MoveFailure(MoveFaceError::kFailed);
    }
    return *back;
  }

  // No more than `most`, since finding all can take long.
  std::size_t CountCrossings(const Mesh& mesh, std::size_t most) const {
    const auto found = FindCrossings(
        mesh, {.max_lines = most, .should_stop = [this] { return progress_.is_canceled(); }});
    if (!found) {
      throw MoveFailure(MoveFaceError::kCanceled);
    }
    return found->lines.size();
  }

  bool HasNewCrossings(const Mesh& mesh) const {
    if (CountCrossings(mesh, 1) == 0) {
      return false;
    }
    const std::size_t before = CountCrossings(*mesh_, CrossingOptions().max_lines);
    return before == 0 || CountCrossings(mesh, before + 1) > before;
  }

  // Whether something that isn't connected with the face is where the face moves, such as a space
  // inside. It would be passed without crossing anything.
  bool TouchesOtherShells(const std::set<std::uint32_t>& moved) const {
    std::vector<std::uint32_t> parents(placed_.vertices.size());
    std::iota(parents.begin(), parents.end(), 0U);
    const auto root = [&](std::uint32_t corner) {
      while (parents[corner] != corner) {
        parents[corner] = parents[parents[corner]];
        corner = parents[corner];
      }
      return corner;
    };
    for (const Triangle& t : placed_.triangles) {
      parents[root(t[1])] = root(t[0]);
      parents[root(t[2])] = root(t[0]);
    }
    const std::uint32_t own = root(*moved.begin());
    std::optional<Swept> swept;
    std::set<std::uint32_t> done = {own};
    for (const Triangle& t : placed_.triangles) {
      if (!done.insert(root(t[0])).second) {
        continue;
      }
      if (!swept) {
        swept = SweptBetween(0, distance_, false);
      }
      if (IsInside(*swept, placed_.vertices[t[0]])) {
        return true;
      }
    }
    return false;
  }

  // The space through which the face moves.
  struct Swept {
    std::vector<Vec3d> vertices;
    std::vector<Triangle> triangles;
  };

  static bool IsInside(const Swept& swept, const Vec3d& place) {
    // Not along any usual direction, so that it doesn't pass through edges.
    const Vec3d ray{0.5377, 0.3291, 0.7763};
    bool is_inside = false;
    for (const Triangle& t : swept.triangles) {
      const Vec3d a = swept.vertices[t[1]] - swept.vertices[t[0]];
      const Vec3d b = swept.vertices[t[2]] - swept.vertices[t[0]];
      const Vec3d p = Cross(ray, b);
      const double volume = Dot(a, p);
      if (volume == 0) {
        continue;
      }
      const Vec3d from = place - swept.vertices[t[0]];
      const double u = Dot(from, p) / volume;
      const Vec3d q = Cross(from, a);
      const double v = Dot(ray, q) / volume;
      if (u >= 0 && v >= 0 && u + v <= 1 && Dot(b, q) / volume > 0) {
        is_inside = !is_inside;
      }
    }
    return is_inside;
  }

  double AreaOf(const BorderLoop& loop) const {
    const Vec3d& start = placed_.vertices[loop.corners.front()];
    double sum = 0;
    for (std::size_t i = 1; i + 1 < loop.corners.size(); ++i) {
      sum += Dot(Cross(placed_.vertices[loop.corners[i]] - start,
                       placed_.vertices[loop.corners[i + 1]] - start),
                 normal_) /
             2;
    }
    return sum;
  }

  // Holes in the face stay open when it is pulled out. When it is pushed in farther than they are
  // deep, nothing may be left at their ends. The same is true of what stands on the face the other
  // way around. So then their area is swept too.
  bool IsFilled(const BorderLoop& loop) const {
    return AreaOf(loop) < 0 && std::ranges::all_of(loop.corners, [&](std::uint32_t corner) {
             return std::ranges::all_of(sides_.at(corner), [&](const SidePlane& side) {
               return side.is_convex == (distance_ < 0);
             });
           });
  }

  Swept SweptBetween(double from, double to, bool overlaps) const {
    if (from > to) {
      std::swap(from, to);
    }
    Swept result;
    manifold::PolygonsIdx outline;
    std::vector<Triangle> walls;
    for (const BorderLoop& loop : loops_) {
      if (overlaps && IsFilled(loop)) {
        continue;
      }
      // Below, and then above it.
      const auto first = static_cast<std::uint32_t>(result.vertices.size());
      manifold::SimplePolygonIdx polygon;
      const auto count = static_cast<std::uint32_t>(loop.corners.size());
      const std::vector<Slide> low_ends = SlidesOf(loop, from, overlaps);
      const std::vector<Slide> high_ends = SlidesOf(loop, to, overlaps);
      for (std::uint32_t i = 0; i < count; ++i) {
        const Vec3d& place = placed_.vertices[loop.corners[i]];
        result.vertices.push_back(place + low_ends[i].movement);
        result.vertices.push_back(place + high_ends[i].movement);
        const Vec3d& far_end = result.vertices[result.vertices.size() - (distance_ > 0 ? 1 : 2)];
        polygon.push_back({{Dot(far_end, x_), Dot(far_end, y_)}, static_cast<int>(first + 2 * i)});
      }
      for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t low = first + 2 * i;
        const std::uint32_t next = first + 2 * ((i + 1) % count);
        const Vec3d before =
            placed_.vertices[loop.corners[(i + 1) % count]] - placed_.vertices[loop.corners[i]];
        const std::uint32_t side = distance_ > 0 ? 1 : 0;
        const Vec3d after = result.vertices[next + side] - result.vertices[low + side];
        constexpr double kShort = 1e-3;
        if (Length(before) > kShort && Dot(before, after) <= 0) {
          throw MoveFailure(MoveFaceError::kTooFar);
        }
        walls.push_back({low, next, next + 1});
        walls.push_back({low, next + 1, low + 1});
      }
      outline.push_back(std::move(polygon));
    }
    for (const manifold::ivec3& t : manifold::TriangulateIdx(outline)) {
      const auto a = static_cast<std::uint32_t>(t[0]);
      const auto b = static_cast<std::uint32_t>(t[1]);
      const auto c = static_cast<std::uint32_t>(t[2]);
      result.triangles.push_back({a, c, b});
      result.triangles.push_back({a + 1, b + 1, c + 1});
    }
    result.triangles.insert(result.triangles.end(), walls.begin(), walls.end());
    return result;
  }

  MovedFace AddedOrCut() const {
    const Swept swept = SweptBetween(distance_ > 0 ? -kOverlap : kOverlap, distance_, true);
    std::vector<Vec3f> vertices;
    std::ranges::transform(swept.vertices, std::back_inserter(vertices), ToFloat);
    const Mesh::CreateResult created = Mesh::Create(std::move(vertices), swept.triangles);
    const MeshPtr* tool = std::get_if<MeshPtr>(&created);
    if (tool == nullptr || CountCrossings(**tool, 1) > 0) {
      throw MoveFailure(MoveFaceError::kTooFar);
    }
    const std::vector<SolidGroup> groups = {
        {.added = {{.mesh = mesh_, .transform = {}, .is_traced = true}}, .removed = {}},
        {.added = {{.mesh = *tool, .transform = Back(), .is_traced = false}}, .removed = {}}};
    auto combined = CombineGroups(
        groups, distance_ > 0 ? BooleanOperation::kMerge : BooleanOperation::kSubtract, progress_);
    if (const auto* error = std::get_if<SolidError>(&combined)) {
      switch (error->kind) {
        case SolidError::Kind::kCanceled:
          throw MoveFailure(MoveFaceError::kCanceled);
        case SolidError::Kind::kNotSolid:
          throw MoveFailure(error->group == 0 ? MoveFaceError::kNotSolid : MoveFaceError::kTooFar);
        default:
          throw MoveFailure(MoveFaceError::kFailed);
      }
    }
    auto& mesh = std::get<SolidMesh>(combined);
    if (!mesh.mesh) {
      throw MoveFailure(MoveFaceError::kNothingLeft);
    }
    return {.mesh = std::move(mesh), .has_same_triangles = false};
  }

  MeshPtr mesh_;
  Matrix4 world_;
  double distance_;
  SolidProgress& progress_;
  WorldMesh placed_;
  std::vector<std::uint32_t> face_;
  Vec3d normal_;
  Vec3d x_;  // Along the face, as is `y_`.
  Vec3d y_;
  std::vector<BorderLoop> loops_;
  std::map<std::uint32_t, std::vector<SidePlane>> sides_;  // At each corner of the border.
};

}  // namespace

std::vector<std::uint32_t> FlatFaceAt(const Mesh& mesh, const Matrix4& world,
                                      std::size_t triangle) {
  return FlatFaceAt(WorldMesh(mesh, world), triangle);
}

std::variant<MovedFace, MoveFaceError> MoveFace(const MeshPtr& mesh, const Matrix4& world,
                                                std::size_t triangle, double distance_mm,
                                                SolidProgress& progress) {
  try {
    return FaceMover(mesh, world, triangle, distance_mm, progress).Move();
  } catch (const MoveFailure& failure) {
    return failure.error();
  } catch (const std::exception&) {
    // No memory, or an outline that can't be filled.
    return MoveFaceError::kFailed;
  }
}

}  // namespace mulciber
