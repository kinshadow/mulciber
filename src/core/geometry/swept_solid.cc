#include "core/geometry/swept_solid.h"

#include <manifold/manifold.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <map>
#include <optional>
#include <utility>

#include "core/geometry/corner_move.h"
#include "core/geometry/flat_faces.h"
#include "core/geometry/solid_progress_impl.h"

namespace mulciber {
namespace {

using manifold::Manifold;
using Kind = SolidError::Kind;

// Thrown and caught only in this file.
struct Failure : std::exception {
  explicit Failure(Kind why) : kind(why) {}
  Kind kind;
};

manifold::vec3 ToVec3(const Vec3d& v) { return {v.x, v.y, v.z}; }

class Sweeper {
 public:
  Sweeper(const Sweep& sweep, SolidProgress& progress)
      : sweep_(sweep),
        progress_(progress),
        sign_(sweep.distance_mm < 0 ? -1 : 1),
        distance_(std::abs(sweep.distance_mm)),
        id_(Manifold::ReserveIDs(1)) {
    double size = 0;
    for (const Vec3d& place : sweep.places) {
      size = std::max({size, std::abs(place.x), std::abs(place.y), std::abs(place.z)});
    }
    // What the numbers of a file round.
    rounding_ = size * 2e-6;
  }

  SweptSolid Run() {
    FindFaces();
    std::vector<Manifold> pieces;
    AddFaces(pieces);
    AddEdgesAndCorners(pieces);
    progress_.impl().has_started = true;
    const Manifold solid = Whole();
    const Manifold swept = Checked(Manifold::BatchBoolean(pieces, manifold::OpType::Add));
    return ToResult(Checked(sign_ > 0 ? solid + swept : solid - swept));
  }

 private:
  Manifold Checked(const Manifold& solid) const {
    Manifold done = solid.WithContext(progress_.impl().context);
    switch (done.Status()) {
      case Manifold::Error::NoError:
        return done;
      case Manifold::Error::Cancelled:
        throw Failure(Kind::kCanceled);
      case Manifold::Error::ResultTooLarge:
        throw Failure(Kind::kTooLarge);
      default:
        throw Failure(Kind::kFailed);
    }
  }

  void CheckCanceled() const {
    if (progress_.is_canceled()) {
      throw Failure(Kind::kCanceled);
    }
  }

  // Where it goes from each face, with length 1.
  Vec3d WayOf(std::uint32_t triangle) const { return ways_[faces_.numbers[triangle]]; }
  const Vec3d& PlaceOf(std::uint32_t vertex) const { return sweep_.places[vertex]; }

  // Triangles in one plane move as one.
  void FindFaces() {
    faces_ =
        FindFlatFaces(sweep_.places, sweep_.triangles, sweep_.normals, sweep_.across, rounding_);
    for (const std::uint32_t largest : faces_.largest) {
      ways_.push_back(sweep_.normals[largest] * sign_);
    }
  }

  // A marked solid with one number for each triangle, by which its source is found later.
  Manifold FromTriangles(manifold::MeshGL64 mesh, const std::vector<std::uint32_t>& sources) {
    mesh.runIndex = {0, mesh.triVerts.size()};
    mesh.runOriginalID = {id_};
    if (sweep_.is_traced) {
      for (const std::uint32_t source : sources) {
        mesh.faceID.push_back(sources_.size());
        sources_.push_back(source);
      }
    }
    return Manifold(mesh);
  }

  Manifold Whole() {
    manifold::MeshGL64 mesh;
    mesh.numProp = 3;
    for (const Vec3d& place : sweep_.places) {
      mesh.vertProperties.insert(mesh.vertProperties.end(), {place.x, place.y, place.z});
    }
    std::vector<std::uint32_t> sources;
    for (std::uint32_t i = 0; i < sweep_.triangles.size(); ++i) {
      const Triangle& t = sweep_.triangles[i];
      mesh.triVerts.insert(mesh.triVerts.end(), t.begin(), t.end());
      sources.push_back(i);
    }
    return Checked(FromTriangles(std::move(mesh), sources));
  }

  // All between some triangles of a face and where they go.
  Manifold Prism(std::span<const std::uint32_t> members, const Vec3d& way) {
    manifold::MeshGL64 mesh;
    mesh.numProp = 3;
    std::vector<std::uint32_t> sources;
    std::map<std::uint32_t, std::uint64_t> numbers;
    const auto number_of = [&](std::uint32_t vertex) {
      const auto [known, is_new] = numbers.try_emplace(vertex, numbers.size() * 2);
      if (is_new) {
        for (const Vec3d& place : {PlaceOf(vertex), PlaceOf(vertex) + way * distance_}) {
          mesh.vertProperties.insert(mesh.vertProperties.end(), {place.x, place.y, place.z});
        }
      }
      return known->second;
    };
    const auto add = [&](std::uint64_t a, std::uint64_t b, std::uint64_t c, std::uint32_t source) {
      if (sign_ < 0) {
        std::swap(b, c);
      }
      mesh.triVerts.insert(mesh.triVerts.end(), {a, b, c});
      sources.push_back(source);
    };
    const bool is_single = members.size() == 1;
    for (const std::uint32_t triangle : members) {
      const Triangle& t = sweep_.triangles[triangle];
      const std::array<std::uint64_t, 3> n = {number_of(t[0]), number_of(t[1]), number_of(t[2])};
      add(n[0], n[2], n[1], triangle);
      add(n[0] + 1, n[1] + 1, n[2] + 1, triangle);
      for (std::uint32_t k = 0; k < 3; ++k) {
        const std::uint32_t other = sweep_.across[triangle * 3 + k] / 3;
        if (is_single || faces_.numbers[other] != faces_.numbers[triangle]) {
          const std::uint64_t a = n.at(k);
          const std::uint64_t b = n.at((k + 1) % 3);
          add(a, b, b + 1, triangle);
          add(a, b + 1, a + 1, triangle);
        }
      }
    }
    return FromTriangles(std::move(mesh), sources);
  }

  void AddFaces(std::vector<Manifold>& pieces) {
    for (std::size_t face = 0; face < faces_.members.size(); ++face) {
      CheckCanceled();
      const std::vector<std::uint32_t>& members = faces_.members[face];
      if (Manifold all = Prism(members, ways_[face]); all.Status() == Manifold::Error::NoError) {
        pieces.push_back(std::move(all));
        continue;
      }
      for (const std::uint32_t& triangle : members) {
        pieces.push_back(Prism({&triangle, 1}, ways_[face]));
      }
    }
  }

  // Each of its triangles belongs to the one of `around` that faces the same way most.
  void AddHull(const std::vector<Vec3d>& points, std::span<const std::uint32_t> around,
               std::vector<Manifold>& pieces) {
    std::vector<manifold::vec3> all(points.size());
    std::ranges::transform(points, all.begin(), ToVec3);
    Manifold hull = Manifold::Hull(all);
    // One without a volume only joins faces that are almost in one plane.
    if (hull.Status() != Manifold::Error::NoError || hull.IsEmpty()) {
      return;
    }
    if (sweep_.is_traced) {
      manifold::MeshGL64 mesh = hull.GetMeshGL64();
      mesh.faceID.clear();
      mesh.runTransform.clear();
      std::vector<std::uint32_t> sources(mesh.NumTri());
      for (std::size_t i = 0; i < sources.size(); ++i) {
        const auto place = [&](std::size_t k) {
          const std::size_t at = mesh.triVerts[i * 3 + k] * mesh.numProp;
          return Vec3d{mesh.vertProperties[at], mesh.vertProperties[at + 1],
                       mesh.vertProperties[at + 2]};
        };
        const Vec3d a = place(0);
        const Vec3d normal = Cross(place(1) - a, place(2) - a);
        sources[i] = *std::ranges::max_element(
            around, {}, [&](std::uint32_t triangle) { return Dot(WayOf(triangle), normal); });
      }
      hull = FromTriangles(std::move(mesh), sources);
    }
    pieces.push_back(std::move(hull));
  }

  // Where the faces beside an edge that opens meet again, for a distance of 1. Nothing if they come
  // together instead.
  std::optional<Vec3d> MeetingOf(Side side) const {
    const std::uint32_t triangle = side / 3;
    const std::uint32_t other = sweep_.across[side] / 3;
    if (faces_.numbers[triangle] == faces_.numbers[other]) {
      return std::nullopt;
    }
    const Vec3d a = WayOf(triangle);
    const Vec3d b = WayOf(other);
    const Vec3d along =
        PlaceOf(SideEnd(sweep_.triangles, side)) - PlaceOf(SideStart(sweep_.triangles, side));
    if (Dot(Cross(a, b), along) * sign_ <= 1e-7 * Length(along)) {
      return std::nullopt;
    }
    const Vec3d sum = a + b;
    const double size = Length(sum);
    if (!(size > 0)) {
      return std::nullopt;
    }
    return sum * (std::min(2 / size, kFarthestCorner) / size);
  }

  struct Corner {
    std::vector<std::uint32_t> faces;  // Each once.
    std::vector<Vec3d> meetings;       // Of the edges that open.
    bool has_closing = false;
    std::vector<std::uint32_t> triangles;  // One of each.
  };

  void AddEdgesAndCorners(std::vector<Manifold>& pieces) {
    std::vector<Corner> corners(sweep_.places.size());
    for (Side side = 0; side < sweep_.across.size(); ++side) {
      CheckCanceled();
      const std::uint32_t triangle = side / 3;
      const std::uint32_t face = faces_.numbers[triangle];
      const std::uint32_t from = SideStart(sweep_.triangles, side);
      const std::uint32_t to = SideEnd(sweep_.triangles, side);
      if (std::ranges::find(corners[from].faces, face) == corners[from].faces.end()) {
        corners[from].faces.push_back(face);
        corners[from].triangles.push_back(triangle);
      }
      const Side other = sweep_.across[side];
      if (other < side || faces_.numbers[other / 3] == face) {
        continue;
      }
      const std::optional<Vec3d> meeting = MeetingOf(side);
      if (!meeting) {
        corners[from].has_closing = corners[to].has_closing = true;
        continue;
      }
      corners[from].meetings.push_back(*meeting);
      corners[to].meetings.push_back(*meeting);
      std::vector<Vec3d> points;
      for (const Vec3d& place : {PlaceOf(from), PlaceOf(to)}) {
        points.push_back(place);
        for (const Vec3d& way : {ways_[face], WayOf(other / 3), *meeting}) {
          points.push_back(place + way * distance_);
        }
      }
      AddHull(points, std::array{triangle, other / 3}, pieces);
    }
    for (std::uint32_t vertex = 0; vertex < corners.size(); ++vertex) {
      CheckCanceled();
      const Corner& corner = corners[vertex];
      if (corner.faces.size() < 3 || corner.meetings.size() < 2) {
        continue;
      }
      const Vec3d& place = PlaceOf(vertex);
      std::vector<Vec3d> points = {place};
      CornerMove move;
      for (const std::uint32_t face : corner.faces) {
        points.push_back(place + ways_[face] * distance_);
        move.Add(ways_[face], 1);
      }
      for (const Vec3d& meeting : corner.meetings) {
        points.push_back(place + meeting * distance_);
      }
      if (!corner.has_closing) {
        points.push_back(place + move.Solve() * distance_);
      }
      AddHull(points, corner.triangles, pieces);
    }
  }

  SweptSolid ToResult(Manifold solid) {
    if (solid.IsEmpty()) {
      return {};
    }
    if (!sweep_.is_traced) {
      solid = Checked(solid.AsOriginal().Simplify(rounding_));
    }
    manifold::mat3x4 transform;
    for (int column = 0; column < 4; ++column) {
      for (int row = 0; row < 3; ++row) {
        transform[column][row] =
            sweep_.to_result.at(static_cast<std::size_t>(row), static_cast<std::size_t>(column));
      }
    }
    const manifold::MeshGL output = Checked(solid.Transform(transform)).GetMeshGL();
    std::vector<Vec3f> vertices;
    vertices.reserve(output.NumVert());
    for (std::size_t i = 0; i < output.vertProperties.size(); i += output.numProp) {
      vertices.push_back(
          {output.vertProperties[i], output.vertProperties[i + 1], output.vertProperties[i + 2]});
    }
    std::vector<Triangle> triangles;
    triangles.reserve(output.NumTri());
    for (std::size_t i = 0; i < output.triVerts.size(); i += 3) {
      triangles.push_back({output.triVerts[i], output.triVerts[i + 1], output.triVerts[i + 2]});
    }
    SweptSolid result;
    if (sweep_.is_traced) {
      result.sources.reserve(triangles.size());
      for (const std::uint32_t number : output.faceID) {
        result.sources.push_back(number < sources_.size() ? sources_[number] : 0);
      }
    }
    auto mesh = Mesh::Create(std::move(vertices), std::move(triangles));
    if (!std::holds_alternative<MeshPtr>(mesh)) {
      throw Failure(Kind::kFailed);
    }
    result.mesh = std::get<MeshPtr>(std::move(mesh));
    return result;
  }

  const Sweep& sweep_;
  SolidProgress& progress_;
  double sign_;
  double distance_;
  std::uint32_t id_;
  double rounding_ = 0;
  FlatFaces faces_;
  std::vector<Vec3d> ways_;             // For each face.
  std::vector<std::uint32_t> sources_;  // For each number that was given.
};

}  // namespace

std::variant<SweptSolid, SolidError> MakeSweptSolid(const Sweep& sweep, SolidProgress& progress) {
  try {
    return Sweeper(sweep, progress).Run();
  } catch (const Failure& failure) {
    return SolidError{.kind = failure.kind};
  } catch (const std::exception&) {
    return SolidError{.kind = Kind::kFailed};
  }
}

}  // namespace mulciber
