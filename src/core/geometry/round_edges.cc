#include "core/geometry/round_edges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <limits>
#include <map>
#include <new>
#include <numbers>
#include <optional>
#include <set>
#include <utility>

#include "core/geometry/corner_move.h"
#include "core/geometry/surface_finder.h"

namespace mulciber {
namespace {

using Kind = RoundEdgesError::Kind;

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

// Thrown and caught only in this file.
struct Failure : std::exception {
  explicit Failure(RoundEdgesError why) : error(std::move(why)) {}
  RoundEdgesError error;
};

// What is cut away or filled along an edge is a bar. It has the edge on one side and a part of a
// circle on the other, and lies between sections across it. All sections have the same points: one
// beside the edge, one beside the left surface, those of the arc from there to the right surface,
// and one beside that. "Beside" is a little outside, so that no two surfaces lie in each other.
using Section = std::vector<Vec3d>;

constexpr std::size_t kTip = 0;
constexpr std::size_t kFirstOfArc = 2;

// A straight piece of it, without its ends.
struct Piece {
  std::uint32_t edge = 0;
  bool is_reversed = false;
  std::uint32_t from = 0;
  std::uint32_t to = 0;
  Vec3d way;  // With length 1.
  std::uint32_t left_surface = 0;
  std::uint32_t right_surface = 0;
  // Across the edge, from a place on it. The normals point away from the middle of the circle.
  Vec3d middle = {};
  std::array<Vec3d, 2> normals = {};
  Section points = {};
  double beside = 0;  // How far the points beside it are away.

  Piece Reversed() const {
    Piece result = *this;
    result.is_reversed = !is_reversed;
    std::swap(result.from, result.to);
    result.way = way * -1;
    std::swap(result.left_surface, result.right_surface);
    std::swap(result.normals[0], result.normals[1]);
    std::reverse(result.points.begin() + 1, result.points.end());
    return result;
  }
};

// What happens where pieces end.
enum class Joint {
  kEnd,     // Each ends by itself.
  kGoesOn,  // Two are one bar.
  kBall,
};

class MeshMaker {
 public:
  std::uint32_t Add(const Vec3d& place) {
    vertices_.push_back(ToFloat(place));
    return static_cast<std::uint32_t>(vertices_.size() - 1);
  }
  std::vector<std::uint32_t> Add(const Section& section) {
    std::vector<std::uint32_t> result;
    result.reserve(section.size());
    for (const Vec3d& place : section) {
      result.push_back(Add(place));
    }
    return result;
  }
  void Add(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    if (a != b && b != c && c != a) {
      triangles_.push_back({a, b, c});
    }
  }
  // A section as an end. Every point of it can be seen from the first.
  void Close(const std::vector<std::uint32_t>& section, bool is_turned) {
    for (std::size_t i = 1; i + 1 < section.size(); ++i) {
      Add(section[0], section[is_turned ? i + 1 : i], section[is_turned ? i : i + 1]);
    }
  }
  void Join(const std::vector<std::uint32_t>& a, const std::vector<std::uint32_t>& b) {
    for (std::size_t i = 0; i < a.size(); ++i) {
      const std::size_t next = (i + 1) % a.size();
      Add(a[i], a[next], b[next]);
      Add(a[i], b[next], b[i]);
    }
  }
  // With its front outside.
  MeshPtr Finish() && {
    double volume = 0;
    for (const Triangle& t : triangles_) {
      const Vec3d origin = ToDouble(vertices_[0]);
      volume += Dot(ToDouble(vertices_[t[0]]) - origin,
                    Cross(ToDouble(vertices_[t[1]]) - origin, ToDouble(vertices_[t[2]]) - origin));
    }
    if (volume < 0) {
      for (Triangle& t : triangles_) {
        std::swap(t[1], t[2]);
      }
    }
    auto made = Mesh::Create(std::move(vertices_), std::move(triangles_));
    if (!std::holds_alternative<MeshPtr>(made)) {
      throw Failure({.kind = Kind::kFailed});
    }
    return std::get<MeshPtr>(std::move(made));
  }

 private:
  std::vector<Vec3f> vertices_;
  std::vector<Triangle> triangles_;
};

// All outer or all inner edges that were chosen.
class BarMaker {
 public:
  BarMaker(const SharpEdges& edges, bool is_inner, const EdgeShape& shape, std::size_t arc_steps,
           std::map<std::uint32_t, SurfaceFinder>& finders, const SolidProgress& progress)
      : edges_(edges),
        sign_(is_inner ? -1 : 1),
        shape_(shape),
        arc_steps_(arc_steps),
        finders_(finders),
        progress_(progress) {}

  std::vector<MeshPtr> Make(std::span<const std::uint32_t> chosen) {
    for (const Run& run : RunsOf(chosen)) {
      CheckCanceled();
      if (auto piece = PieceOf(run)) {
        pieces_.push_back(*std::move(piece));
      }
    }
    FailIfTooLarge();
    for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
      at_[pieces_[i].from].push_back(i);
      at_[pieces_[i].to].push_back(i);
    }
    FindCornerFaces();
    FindOverlaps();
    std::vector<MeshPtr> result;
    for (const auto& [vertex, around] : at_) {
      if (around.size() == 2 && GoesOn(vertex, around)) {
        joints_[vertex] = Joint::kGoesOn;
      } else if (around.size() > 2 && !shape_.is_bevel) {
        if (MeshPtr ball = BallAt(vertex, around)) {
          joints_[vertex] = Joint::kBall;
          result.push_back(std::move(ball));
        }
      }
    }
    std::vector<std::uint8_t> is_done(pieces_.size());
    for (const bool closed : {false, true}) {
      for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
        CheckCanceled();
        const bool starts = JointAt(pieces_[i].from) != Joint::kGoesOn;
        const bool ends = JointAt(pieces_[i].to) != Joint::kGoesOn;
        if (is_done[i] == 0 && (closed || starts || ends)) {
          result.push_back(Bar(
              LineFrom(starts || !ends ? pieces_[i] : pieces_[i].Reversed(), i, is_done), closed));
        }
      }
    }
    FailIfTooLarge();
    return result;
  }

 private:
  // Edges in one line between the same two flat faces, such as where a cut has left more corners
  // than needed.
  struct Run {
    std::uint32_t edge = 0;  // The first.
    std::uint32_t from = 0;
    std::uint32_t to = 0;
  };

  std::vector<Run> RunsOf(std::span<const std::uint32_t> chosen) {
    std::map<std::uint32_t, std::vector<std::uint32_t>> at;
    for (const std::uint32_t edge : chosen) {
      for (const std::uint32_t end : edges_.edges()[edge].ends) {
        at[end].push_back(edge);
      }
    }
    const auto faces_of = [&](const SharpEdge& edge) {
      return std::minmax({edges_.FlatFaceOf(edge.left), edges_.FlatFaceOf(edge.right)});
    };
    std::set<std::uint32_t> done;
    std::vector<Run> result;
    for (const std::uint32_t edge : chosen) {
      if (!done.insert(edge).second) {
        continue;
      }
      const SharpEdge& first = edges_.edges()[edge];
      std::array<std::uint32_t, 2> ends = first.ends;
      std::vector<std::uint32_t>& all = runs_[edge];
      all = {edge};
      for (std::uint32_t& end : ends) {
        while (at[end].size() == 2) {
          const std::uint32_t next = at[end][done.contains(at[end][0]) ? 1 : 0];
          const SharpEdge& other = edges_.edges()[next];
          if (faces_of(first) != faces_of(other) || !done.insert(next).second) {
            break;
          }
          all.push_back(next);
          end = other.ends[other.ends[0] == end ? 1 : 0];
        }
      }
      result.push_back({.edge = edge, .from = ends[0], .to = ends[1]});
    }
    LeaveOutShort(result);
    return result;
  }

  // Pieces that are so short that their direction means little. Those beside them meet instead.
  void LeaveOutShort(std::vector<Run>& runs) {
    std::map<std::uint32_t, int> counts;
    for (const Run& run : runs) {
      ++counts[run.from];
      ++counts[run.to];
    }
    constexpr double kShort = 0.03;
    constexpr double kTinyMm = 0.002;  // Even at corners.
    std::size_t rest = runs.size();
    std::vector<Run> kept;
    for (const Run& run : runs) {
      const std::uint32_t from = VertexFor(run.from);
      const std::uint32_t to = VertexFor(run.to);
      const double length = Length(PlaceOf(to) - PlaceOf(from));
      const bool is_in_line = counts[from] == 2 && counts[to] == 2;
      if (from != to && rest > 3 &&
          (length < kTinyMm || (is_in_line && length < kShort * shape_.size_mm))) {
        moved_[to] = from;
        counts[from] += counts[to] - 2;
        --rest;
      } else {
        kept.push_back(run);
      }
    }
    for (Run& run : kept) {
      run.from = VertexFor(run.from);
      run.to = VertexFor(run.to);
    }
    runs = std::move(kept);
  }

  // The one that stands for a vertex, if pieces were left out.
  std::uint32_t VertexFor(std::uint32_t vertex) const {
    for (auto next = moved_.find(vertex); next != moved_.end(); next = moved_.find(vertex)) {
      vertex = next->second;
    }
    return vertex;
  }

  void IsTooLarge(std::uint32_t edge) {
    const std::vector<std::uint32_t>& all = runs_.at(edge);
    too_large_.insert(too_large_.end(), all.begin(), all.end());
  }

  void FailIfTooLarge() {
    if (!too_large_.empty()) {
      std::ranges::sort(too_large_);
      const auto same = std::ranges::unique(too_large_);
      too_large_.erase(same.begin(), same.end());
      throw Failure({.kind = Kind::kTooLarge, .edges = too_large_});
    }
  }

  void CheckCanceled() const {
    if (progress_.is_canceled()) {
      throw Failure({.kind = Kind::kCanceled});
    }
  }

  const Vec3d& PlaceOf(std::uint32_t vertex) const { return edges_.places()[vertex]; }
  Joint JointAt(std::uint32_t vertex) const {
    const auto found = joints_.find(vertex);
    return found == joints_.end() ? Joint::kEnd : found->second;
  }

  const SurfaceFinder& FinderOf(std::uint32_t surface) { return finders_.at(surface); }

  // Where a ball, or the end of a bevel, touches the surface beside an edge.
  struct Touch {
    Vec3d place;
    Vec3d normal;  // Away from the middle.
  };

  // Nothing if the edge has no length.
  std::optional<Piece> PieceOf(const Run& run) {
    const SharpEdge& edge = edges_.edges()[run.edge];
    const Vec3d& a = PlaceOf(run.from);
    const Vec3d& b = PlaceOf(run.to);
    const double length = Length(b - a);
    if (!(length > 0)) {
      return std::nullopt;
    }
    Piece piece{.edge = run.edge,
                .from = run.from,
                .to = run.to,
                .way = (b - a) * (1 / length),
                .left_surface = edges_.surfaces()[edge.left],
                .right_surface = edges_.surfaces()[edge.right]};
    const Vec3d place = (a + b) * 0.5;
    piece.normals = {edges_.NormalOf(edge.left) * sign_, edges_.NormalOf(edge.right) * sign_};
    const bool fits = shape_.is_bevel ? FitBevel(edge, place, piece) : FitBall(edge, place, piece);
    if (!fits) {
      IsTooLarge(run.edge);
      return std::nullopt;
    }
    // Out to where the surfaces beside it may bulge between the edge and the arc.
    piece.beside = std::max(Bulge(edge.left, place, piece.points[kFirstOfArc], piece.normals[0]),
                            Bulge(edge.right, place, piece.points.back(), piece.normals[1]));
    FinishSection(piece);
    return piece;
  }

  double Beside() const { return std::clamp(shape_.size_mm * 0.02, 1e-3, 0.02); }

  double Bulge(std::uint32_t triangle, const Vec3d& place, const Vec3d& touch,
               const Vec3d& normal) {
    double most = 0;
    for (const double part : {0.25, 0.5, 0.75}) {
      const Vec3d between = place + touch * part;
      const NearestPlace found = FinderOf(edges_.surfaces()[triangle]).NearestTo(between);
      most = std::max(most, Dot(found.point - between, normal));
    }
    return Beside() + most * 1.5;
  }

  // Adds the points beside the arc.
  void FinishSection(Piece& piece) const {
    const Vec3d sum = piece.normals[0] + piece.normals[1];
    piece.points[kTip] = sum * (2 / Dot(sum, sum) * piece.beside);
    piece.points[1] = piece.points[kFirstOfArc] + piece.normals[0] * piece.beside;
    piece.points.push_back(piece.points.back() + piece.normals[1] * piece.beside);
  }

  // Where the surface beside the edge is nearest. Its own plane if both sides are the same surface,
  // since then the other side could be nearer.
  Touch NearestTo(const Vec3d& middle, std::uint32_t triangle, std::uint32_t other) {
    const Vec3d plane = edges_.NormalOf(triangle) * sign_;
    const std::uint32_t surface = edges_.surfaces()[triangle];
    if (surface == edges_.surfaces()[other]) {
      const Vec3d& on = PlaceOf(edges_.triangles()[triangle][0]);
      return {middle + plane * Dot(on - middle, plane), plane};
    }
    const NearestPlace found = FinderOf(surface).NearestTo(middle);
    const Vec3d way = found.point - middle;
    // The triangle there may be too thin to have a good normal.
    const Vec3d normal = found.distance > edges_.rounding_mm() ? way * (1 / found.distance) : plane;
    constexpr double kBehind = -0.2;
    return {found.point, Dot(normal, plane) > kBehind ? normal : Vec3d()};
  }

  // Lets a ball roll between both surfaces to where it touches them.
  bool FitBall(const SharpEdge& edge, const Vec3d& place, Piece& piece) {
    const double radius = shape_.size_mm;
    std::array<Touch, 2> touches = {Touch{place, piece.normals[0]}, Touch{place, piece.normals[1]}};
    Vec3d middle;
    double change = 0;
    constexpr int kMostSteps = 50;
    for (int step = 0; step < kMostSteps; ++step) {
      // As far away from both planes as its radius, across the edge.
      std::array<double, 2> far = {};
      for (std::size_t i = 0; i < 2; ++i) {
        Vec3d& normal = touches.at(i).normal;
        if (!(Dot(normal, normal) > 0)) {
          return false;
        }
        normal = Normalized(normal - piece.way * Dot(normal, piece.way));
        far.at(i) = Dot(touches.at(i).place - place, normal) - radius;
      }
      const Vec3d& a = touches[0].normal;
      const Vec3d& b = touches[1].normal;
      const double both = Dot(a, b);
      const double divisor = 1 - both * both;
      if (divisor < 1e-4) {
        return false;
      }
      const Vec3d next =
          a * ((far[0] - both * far[1]) / divisor) + b * ((far[1] - both * far[0]) / divisor);
      change = Length(next - middle);
      middle = next;
      if (change < radius * 1e-6) {
        break;
      }
      touches = {NearestTo(place + middle, edge.left, edge.right),
                 NearestTo(place + middle, edge.right, edge.left)};
    }
    if (change > radius * 1e-3) {
      return false;
    }
    piece.middle = middle;
    piece.normals = {touches[0].normal, touches[1].normal};
    const double angle = std::atan2(Length(Cross(piece.normals[0], piece.normals[1])),
                                    Dot(piece.normals[0], piece.normals[1]));
    piece.points.assign(kFirstOfArc, {});
    for (std::size_t i = 0; i <= arc_steps_; ++i) {
      const double part = static_cast<double>(i) / static_cast<double>(arc_steps_);
      const Vec3d way = (piece.normals[0] * std::sin((1 - part) * angle) +
                         piece.normals[1] * std::sin(part * angle)) *
                        (1 / std::sin(angle));
      piece.points.push_back(middle + way * radius);
    }
    // It must touch both surfaces, and not hang at the border of one.
    return !IsAtBorder(edge.left, place + middle + piece.normals[0] * radius, piece.normals[0]) &&
           !IsAtBorder(edge.right, place + middle + piece.normals[1] * radius, piece.normals[1]);
  }

  // Whether a place is at a sharp edge of the surface there, and something that touches it there
  // leans over it.
  bool IsAtBorder(std::uint32_t triangle, const Vec3d& place, const Vec3d& normal) {
    const std::uint32_t surface = edges_.surfaces()[triangle];
    const NearestPlace found = FinderOf(surface).NearestTo(place);
    const Facet& facet = FinderOf(surface).facets()[found.facet];
    const Vec3d plane = Cross(facet[1] - facet[0], facet[2] - facet[0]);
    constexpr double kLeans = 0.99999;  // A quarter of a degree.
    if (Dot(plane, normal) * sign_ >= kLeans * Length(plane)) {
      return false;
    }
    const auto at = edges_.NearestTo(triangle, place, shape_.size_mm * 1e-3);
    return at.has_value();
  }

  // Those before and after it in the same line, and those at its ends. They may share some of the
  // surface where they meet. If it is too much, they go backward.
  std::set<std::uint32_t> PiecesNear(std::uint32_t piece) const {
    std::set<std::uint32_t> result = {piece};
    for (std::uint32_t vertex : {pieces_[piece].from, pieces_[piece].to}) {
      const std::vector<std::uint32_t>& around = at_.at(vertex);
      result.insert(around.begin(), around.end());
      std::uint32_t here = piece;
      double way = 0;
      while (way < 4 * shape_.size_mm) {
        const std::vector<std::uint32_t>& both = at_.at(vertex);
        if (both.size() != 2) {
          break;
        }
        here = both[both[0] == here ? 1 : 0];
        if (here == piece) {
          break;
        }
        result.insert(here);
        vertex = pieces_[here].from == vertex ? pieces_[here].to : pieces_[here].from;
        way += Length(PlaceOf(pieces_[here].to) - PlaceOf(pieces_[here].from));
      }
    }
    return result;
  }

  // Two pieces that need the same place on a surface leave too little of it.
  void FindOverlaps() {
    struct Strip {
      std::uint32_t piece = 0;
      double width = 0;
      Vec3d touch;
    };
    std::map<std::uint32_t, std::vector<Strip>> strips;
    for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
      const Piece& piece = pieces_[i];
      const Vec3d place = (PlaceOf(piece.from) + PlaceOf(piece.to)) * 0.5;
      const Vec3d& left = piece.points[kFirstOfArc];
      const Vec3d& right = piece.points[piece.points.size() - 2];
      strips[piece.left_surface].push_back({i, Length(left), place + left});
      strips[piece.right_surface].push_back({i, Length(right), place + right});
    }
    constexpr double kRoom = 0.98;
    for (const auto& [surface, all] : strips) {
      for (const Strip& strip : all) {
        CheckCanceled();
        const std::set<std::uint32_t> beside = PiecesNear(strip.piece);
        const auto is_in = [&](const Strip& other) {
          const Piece& piece = pieces_[other.piece];
          const Vec3d& from = PlaceOf(piece.from);
          const Vec3d& to = PlaceOf(piece.to);
          const Vec3d way = strip.touch - from;
          const double most = other.width + Length(to - from);
          return Dot(way, way) < most * most && !beside.contains(other.piece) &&
                 DistanceToLine(strip.touch, from, to) < kRoom * other.width;
        };
        if (std::ranges::any_of(all, is_in)) {
          IsTooLarge(pieces_[strip.piece].edge);
        }
      }
    }
    FailIfTooLarge();
  }

  bool FitBevel(const SharpEdge& edge, const Vec3d& place, Piece& piece) {
    std::array<Vec3d, 2> ends;
    for (const std::size_t i : {0U, 1U}) {
      const std::uint32_t triangle = i == 0 ? edge.left : edge.right;
      const Vec3d normal = piece.normals.at(i);
      // Along the surface, away from the other one.
      Vec3d way = Normalized(Cross(normal, piece.way));
      if (Dot(way, piece.normals.at(1 - i)) > 0) {
        way = way * -1;
      }
      // On a bent surface, straight on leads to a place that is nearer.
      double aim = shape_.size_mm;
      Vec3d there;
      constexpr int kSteps = 8;
      for (int step = 0; step < kSteps; ++step) {
        there = FinderOf(edges_.surfaces()[triangle]).NearestTo(place + way * aim).point - place;
        there = there - piece.way * Dot(there, piece.way);
        aim += shape_.size_mm - Length(there);
      }
      constexpr double kOff = 0.01;
      if (std::abs(Length(there) - shape_.size_mm) > kOff * shape_.size_mm ||
          !(Dot(there, way) > 0)) {
        return false;
      }
      ends.at(i) = there;
    }
    piece.points.assign(kFirstOfArc, {});
    piece.points.insert(piece.points.end(), ends.begin(), ends.end());
    return true;
  }

  void FindCornerFaces() {
    const auto triangles = edges_.triangles();
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      for (const std::uint32_t end : triangles[i]) {
        const std::uint32_t corner = VertexFor(end);
        if (const auto found = at_.find(corner); found != at_.end()) {
          std::vector<std::uint32_t>& faces = faces_at_[corner];
          const auto is_same = [&](std::uint32_t other) {
            return edges_.FlatFaceOf(other) == edges_.FlatFaceOf(i);
          };
          if (std::ranges::none_of(faces, is_same)) {
            faces.push_back(i);
          }
        }
      }
    }
  }

  Piece LeavingFrom(std::uint32_t vertex, std::uint32_t number) const {
    const Piece& piece = pieces_[number];
    return piece.from == vertex ? piece : piece.Reversed();
  }

  // Where both pieces meet, in the plane between them.
  Section SectionBetween(std::uint32_t vertex, const Piece& before, const Piece& after) const {
    const Vec3d normal = before.way + after.way;
    Section result(before.points.size());
    for (std::size_t i = 0; i < result.size(); ++i) {
      const Vec3d& a = before.points[i];
      const Vec3d& b = after.points[i];
      const Vec3d first = a - before.way * (Dot(a, normal) / Dot(before.way, normal));
      const Vec3d second = b - after.way * (Dot(b, normal) / Dot(after.way, normal));
      result[i] = PlaceOf(vertex) + (first + second) * 0.5;
    }
    return result;
  }

  // Whether two pieces become one bar.
  bool GoesOn(std::uint32_t vertex, const std::vector<std::uint32_t>& around) const {
    const Piece after = LeavingFrom(vertex, around[1]);
    const Piece before = LeavingFrom(vertex, around[0]).Reversed();
    const double along = Dot(before.way, after.way);
    constexpr double kTurnsBack = -0.85;
    if (along < kTurnsBack || (before.left_surface != after.left_surface &&
                               before.right_surface != after.right_surface)) {
      return false;
    }
    constexpr double kAlmostStraight = 0.9;
    if (along > kAlmostStraight) {
      return true;
    }
    // Their ends have to fit onto each other.
    const Vec3d normal = before.way + after.way;
    constexpr double kOff = 0.02;
    for (std::size_t i = kFirstOfArc; i + 1 < before.points.size(); ++i) {
      const Vec3d& a = before.points[i];
      const Vec3d& b = after.points[i];
      const Vec3d first = a - before.way * (Dot(a, normal) / Dot(before.way, normal));
      const Vec3d second = b - after.way * (Dot(b, normal) / Dot(after.way, normal));
      if (Length(first - second) > kOff * shape_.size_mm) {
        return false;
      }
    }
    return true;
  }

  // Where a piece that leaves `vertex` starts, if nothing goes on there. Outside of the solid, a
  // little more than needed. At a wall, exactly there.
  Section SectionAtEnd(std::uint32_t vertex, const Piece& piece) const {
    Section result(piece.points.size());
    for (std::size_t i = 0; i < result.size(); ++i) {
      const Vec3d& point = piece.points[i];
      std::optional<double> outside;
      std::optional<double> wall;
      for (const std::uint32_t triangle : faces_at_.at(vertex)) {
        const std::uint32_t surface = edges_.surfaces()[triangle];
        if (surface == piece.left_surface || surface == piece.right_surface) {
          continue;
        }
        const Vec3d normal = edges_.NormalOf(triangle) * sign_;
        const double slope = -Dot(piece.way, normal);  // Backward along the edge.
        const double back = -Dot(point, normal) / slope;
        constexpr double kLevel = 0.05;
        if (slope > kLevel) {
          outside = std::max(outside.value_or(back), back);
        } else if (slope < -kLevel) {
          wall = std::min(wall.value_or(back), back);
        }
      }
      const double back = wall ? *wall : outside ? *outside + Beside() : 0;
      result[i] = PlaceOf(vertex) + point - piece.way * back;
    }
    return result;
  }

  // The part of a ball between the bars that meet at a corner, or null if they don't fit one.
  MeshPtr BallAt(std::uint32_t vertex, const std::vector<std::uint32_t>& around) {
    const double radius = shape_.size_mm;
    CornerMove move;
    for (const std::uint32_t triangle : faces_at_.at(vertex)) {
      move.Add(edges_.NormalOf(triangle) * sign_, 1);
    }
    const Vec3d middle = move.Solve() * -radius;
    constexpr double kOff = 1e-3;
    std::map<std::uint32_t, Piece> by_right;
    double beside = 0;
    for (const std::uint32_t number : around) {
      Piece piece = LeavingFrom(vertex, number);
      const double along = Dot(middle - piece.middle, piece.way);
      if (along < 0 || Length(middle - piece.middle - piece.way * along) > kOff * radius) {
        return nullptr;
      }
      beside = std::max(beside, piece.beside);
      const std::uint32_t surface = piece.right_surface;
      if (!by_right.emplace(surface, std::move(piece)).second) {
        return nullptr;
      }
    }
    // Around the corner, each ends on the surface where the next one starts.
    std::vector<Piece> ring;
    std::uint32_t surface = by_right.begin()->first;
    for (std::size_t i = 0; i < by_right.size(); ++i) {
      const auto next = by_right.find(surface);
      if (next == by_right.end()) {
        return nullptr;
      }
      ring.push_back(next->second);
      surface = next->second.left_surface;
    }
    if (surface != by_right.begin()->first) {
      return nullptr;
    }
    const Vec3d& corner = PlaceOf(vertex);
    std::vector<Section> sections;
    for (const Piece& piece : ring) {
      Section section;
      const double along = Dot(middle - piece.middle, piece.way);
      for (const Vec3d& point : piece.points) {
        section.push_back(corner + point + piece.way * along);
      }
      // From the right to the left.
      std::reverse(section.begin() + 1, section.end());
      sections.push_back(std::move(section));
    }
    for (std::size_t i = 0; i < ring.size(); ++i) {
      // Exactly the same where they meet.
      Section& next = sections[(i + 1) % ring.size()];
      Section& here = sections[i];
      const Vec3d normal = ring[i].normals[0];
      here[here.size() - 2] = next[kFirstOfArc];
      here.back() = next[1] = next[kFirstOfArc] + normal * beside;
    }
    MeshMaker maker;
    const std::uint32_t outside = maker.Add(corner - middle * (beside / radius));
    Vec3d sum;
    for (const Piece& piece : ring) {
      sum = sum + piece.normals[0];
    }
    const Vec3d center = corner + middle;
    const Vec3d top = Normalized(sum);
    const std::uint32_t top_number = maker.Add(center + top * radius);
    std::vector<std::vector<std::uint32_t>> numbers;
    numbers.reserve(sections.size());
    for (const Section& section : sections) {
      numbers.push_back(maker.Add(section));
    }
    for (std::size_t i = 0; i < ring.size(); ++i) {
      const std::vector<std::uint32_t>& next = numbers[(i + 1) % ring.size()];
      numbers[i][numbers[i].size() - 2] = next[kFirstOfArc];
      numbers[i].back() = next[1];
      ball_ends_[{vertex, ring[i].edge}] = sections[i];
    }
    std::vector<std::uint32_t> border;
    std::vector<Vec3d> border_ways;
    for (std::size_t i = 0; i < ring.size(); ++i) {
      for (std::size_t k = kFirstOfArc; k + 2 < sections[i].size(); ++k) {
        border.push_back(numbers[i][k]);
        border_ways.push_back(Normalized(sections[i][k] - center));
      }
      maker.Close(numbers[i], false);
      const std::uint32_t on_surface = numbers[i].back();
      maker.Add(outside, numbers[i][kTip], on_surface);
      maker.Add(outside, on_surface, numbers[(i + 1) % ring.size()][kTip]);
    }
    // Rings that get smaller toward the top.
    const std::size_t rings = (arc_steps_ + 1) / 2;
    for (std::size_t step = 1; step < rings; ++step) {
      const double part = static_cast<double>(step) / static_cast<double>(rings);
      std::vector<std::uint32_t> inner;
      for (const Vec3d& way : border_ways) {
        const double angle = std::acos(std::clamp(Dot(way, top), -1.0, 1.0));
        const Vec3d between = (way * std::sin((1 - part) * angle) + top * std::sin(part * angle)) *
                              (1 / std::sin(angle));
        inner.push_back(maker.Add(center + between * radius));
      }
      for (std::size_t i = 0; i < border.size(); ++i) {
        const std::size_t next = (i + 1) % border.size();
        maker.Add(border[i], inner[i], inner[next]);
        maker.Add(border[i], inner[next], border[next]);
      }
      border = std::move(inner);
    }
    for (std::size_t i = 0; i < border.size(); ++i) {
      maker.Add(border[i], top_number, border[(i + 1) % border.size()]);
    }
    return std::move(maker).Finish();
  }

  // All pieces from `first` on, up to where nothing goes on, or around.
  std::vector<Piece> LineFrom(const Piece& first, std::uint32_t number,
                              std::vector<std::uint8_t>& is_done) const {
    std::vector<Piece> line = {first};
    is_done[number] = 1;
    while (JointAt(line.back().to) == Joint::kGoesOn) {
      const std::uint32_t vertex = line.back().to;
      const std::vector<std::uint32_t>& both = at_.at(vertex);
      const std::uint32_t next = is_done[both[0]] == 0 ? both[0] : both[1];
      if (is_done[next] != 0) {
        break;
      }
      is_done[next] = 1;
      line.push_back(LeavingFrom(vertex, next));
    }
    return line;
  }

  Section SectionWhereLeaving(std::uint32_t vertex, const Piece& piece) const {
    if (JointAt(vertex) == Joint::kBall) {
      Section result = ball_ends_.at({vertex, piece.edge});
      std::reverse(result.begin() + 1, result.end());
      return result;
    }
    return SectionAtEnd(vertex, piece);
  }

  MeshPtr Bar(const std::vector<Piece>& line, bool is_closed) {
    std::vector<Section> sections;
    sections.reserve(line.size() + 1);
    sections.push_back(is_closed ? SectionBetween(line.front().from, line.back(), line.front())
                                 : SectionWhereLeaving(line.front().from, line.front()));
    for (std::size_t i = 1; i < line.size(); ++i) {
      sections.push_back(SectionBetween(line[i].from, line[i - 1], line[i]));
    }
    if (is_closed) {
      sections.push_back(sections.front());
    } else {
      sections.push_back(SectionWhereLeaving(line.back().to, line.back().Reversed()));
      std::reverse(sections.back().begin() + 1, sections.back().end());
    }
    MeshMaker maker;
    std::vector<std::uint32_t> first;
    std::vector<std::uint32_t> before;
    for (std::size_t i = 0; i < sections.size(); ++i) {
      if (i > 0) {
        for (std::size_t k = kFirstOfArc; k + 1 < sections[i].size(); ++k) {
          // In a bend that is tighter than the ball, it would go backward.
          constexpr double kBack = -1e-4;
          if (Dot(sections[i][k] - sections[i - 1][k], line[i - 1].way) < kBack * shape_.size_mm) {
            IsTooLarge(line[i - 1].edge);
            break;
          }
        }
      }
      const bool is_last = i + 1 == sections.size();
      std::vector<std::uint32_t> now = is_closed && is_last ? first : maker.Add(sections[i]);
      if (i == 0) {
        first = now;
      } else {
        maker.Join(before, now);
      }
      before = std::move(now);
    }
    if (!is_closed) {
      maker.Close(first, true);
      maker.Close(before, false);
    }
    return std::move(maker).Finish();
  }

  const SharpEdges& edges_;
  double sign_;
  EdgeShape shape_;
  std::size_t arc_steps_;
  std::map<std::uint32_t, SurfaceFinder>& finders_;
  const SolidProgress& progress_;
  std::map<std::uint32_t, std::vector<std::uint32_t>> runs_;  // All edges of each, by the first.
  std::map<std::uint32_t, std::uint32_t> moved_;
  std::vector<Piece> pieces_;
  std::map<std::uint32_t, std::vector<std::uint32_t>> at_;        // The pieces at each corner,
  std::map<std::uint32_t, std::vector<std::uint32_t>> faces_at_;  // and a triangle of each face.
  std::map<std::uint32_t, Joint> joints_;
  // For a corner and an edge that ends there, from the right to the left.
  std::map<std::pair<std::uint32_t, std::uint32_t>, Section> ball_ends_;
  std::vector<std::uint32_t> too_large_;
};

std::map<std::uint32_t, SurfaceFinder> FindersFor(const SharpEdges& edges,
                                                  std::span<const std::uint32_t> chosen) {
  std::map<std::uint32_t, std::vector<Triangle>> surfaces;
  for (const std::uint32_t edge : chosen) {
    surfaces[edges.surfaces()[edges.edges()[edge].left]];
    surfaces[edges.surfaces()[edges.edges()[edge].right]];
  }
  for (std::size_t i = 0; i < edges.triangles().size(); ++i) {
    if (const auto found = surfaces.find(edges.surfaces()[i]); found != surfaces.end()) {
      found->second.push_back(edges.triangles()[i]);
    }
  }
  std::vector<Vec3f> places(edges.places().size());
  std::ranges::transform(edges.places(), places.begin(), ToFloat);
  std::map<std::uint32_t, SurfaceFinder> result;
  for (const auto& [surface, triangles] : surfaces) {
    result.emplace(surface, SurfaceFinder(places, triangles));
  }
  return result;
}

std::size_t StepsOfArc(double radius, double degrees) {
  constexpr double kOffMm = 0.005;
  constexpr double kFewest = 4;
  constexpr double kMost = 48;
  const double step = 2 * std::acos(std::max(1 - kOffMm / radius, 0.5));
  return static_cast<std::size_t>(
      std::clamp(std::ceil(degrees * std::numbers::pi / 180 / step), kFewest, kMost));
}

SolidMesh Combined(const std::vector<SolidGroup>& groups, BooleanOperation operation,
                   SolidProgress& progress) {
  auto run = CombineGroups(groups, operation, progress);
  if (const auto* error = std::get_if<SolidError>(&run)) {
    throw Failure(
        {.kind = error->kind == SolidError::Kind::kCanceled ? Kind::kCanceled : Kind::kFailed});
  }
  auto& result = std::get<SolidMesh>(run);
  if (!result.mesh) {
    throw Failure({.kind = Kind::kFailed});
  }
  return std::move(result);
}

// An edge that was chosen, where it was at first.
struct Wanted {
  std::uint32_t number = 0;
  std::array<Vec3d, 2> ends;
  bool is_inner = false;
  std::size_t turn = 0;
};

// Where outer and inner edges meet, those that end there are first. The others then follow the new
// surface, like the rim of a plate after the corner inside of it was rounded.
std::vector<Wanted> InOrder(const SharpEdges& edges, std::span<const std::uint32_t> chosen) {
  std::map<std::uint32_t, std::array<std::vector<std::uint32_t>, 2>> at;  // Positions in `chosen`.
  std::vector<Wanted> result;
  for (const std::uint32_t number : chosen) {
    const SharpEdge& edge = edges.edges()[number];
    for (const std::uint32_t end : edge.ends) {
      at[end].at(edge.is_inner ? 1 : 0).push_back(static_cast<std::uint32_t>(result.size()));
    }
    result.push_back({.number = number,
                      .ends = {edges.places()[edge.ends[0]], edges.places()[edge.ends[1]]},
                      .is_inner = edge.is_inner});
  }
  constexpr std::size_t kMostTurns = 4;  // They can need each other in a circle.
  bool is_changed = true;
  const auto raise = [&](std::uint32_t i, std::size_t turn) {
    if (result[i].turn < std::min(turn, kMostTurns - 1)) {
      result[i].turn = std::min(turn, kMostTurns - 1);
      is_changed = true;
    }
  };
  while (is_changed) {
    is_changed = false;
    for (const auto& [vertex, kinds] : at) {
      for (const std::size_t kind : {0U, 1U}) {
        const std::vector<std::uint32_t>& here = kinds.at(kind);
        if (here.size() < 2) {
          continue;
        }
        std::size_t turn = 0;
        for (const std::uint32_t i : here) {
          turn = std::max(turn, result[i].turn);
        }
        if (const auto& others = kinds.at(1 - kind); others.size() == 1) {
          turn = std::max(turn, result[others[0]].turn + 1);
        }
        for (const std::uint32_t i : here) {
          raise(i, turn);
        }
      }
    }
  }
  return result;
}

// Finds wanted edges again after the mesh has changed, with the number that each had at first.
std::map<std::uint32_t, std::uint32_t> FindAgain(const SharpEdges& edges,
                                                 std::span<const Wanted> wanted,
                                                 std::span<const TriangleSource> sources) {
  std::map<std::uint32_t, std::uint32_t> result;
  const auto all = edges.edges();
  const double reach = 5 * edges.rounding_mm();
  for (std::uint32_t i = 0; i < all.size(); ++i) {
    const Vec3d& a = edges.places()[all[i].ends[0]];
    const Vec3d& b = edges.places()[all[i].ends[1]];
    const auto is_on = [&](const Wanted& one) {
      return one.is_inner == all[i].is_inner &&
             DistanceToLine(a, one.ends[0], one.ends[1]) <= reach &&
             DistanceToLine(b, one.ends[0], one.ends[1]) <= reach;
    };
    if (const auto found = std::ranges::find_if(wanted, is_on); found != wanted.end()) {
      result[i] = found->number;
    }
  }
  // Over new surfaces, from one of them to the next.
  const auto is_new = [&](std::uint32_t i) {
    return sources[all[i].left].triangle == TriangleSource::kNew ||
           sources[all[i].right].triangle == TriangleSource::kNew;
  };
  const std::map<std::uint32_t, std::uint32_t> found = result;
  for (const auto& [edge, number] : found) {
    for (std::uint32_t end : all[edge].ends) {
      std::vector<std::uint32_t> way;
      std::uint32_t here = edge;
      while (true) {
        std::uint32_t next = kNone;
        bool has_arrived = false;
        for (const std::uint32_t i : edges.EdgesAt(end)) {
          if (i == here || all[i].is_inner != all[edge].is_inner) {
            continue;
          }
          has_arrived = has_arrived || found.contains(i);
          if (is_new(i) && !result.contains(i) && std::ranges::find(way, i) == way.end()) {
            next = i;
          }
        }
        if (has_arrived) {
          for (const std::uint32_t i : way) {
            result[i] = number;
          }
          break;
        }
        if (next == kNone) {
          break;
        }
        way.push_back(next);
        end = all[next].ends[all[next].ends[0] == end ? 1 : 0];
        here = next;
      }
    }
  }
  return result;
}

// One more step, for edges that are all outer or all inner.
void RoundSome(const SharpEdges& edges, std::span<const std::uint32_t> some, bool is_inner,
               const EdgeShape& shape, SolidProgress& progress, RoundedEdges& result) {
  double most_degrees = 0;
  for (const std::uint32_t edge : some) {
    most_degrees = std::max(most_degrees, edges.edges()[edge].bend_degrees);
  }
  const std::size_t steps = shape.is_bevel ? 1 : StepsOfArc(shape.size_mm, most_degrees);
  auto finders = FindersFor(edges, some);
  const std::vector<MeshPtr> bars =
      BarMaker(edges, is_inner, shape, steps, finders, progress).Make(some);
  const Matrix4 back = edges.to_world().Inverse().value_or(Matrix4());  // Find() has checked it.
  std::vector<SolidGroup> groups(1);
  groups[0].added.push_back({.mesh = result.mesh, .transform = {}, .is_traced = true});
  std::vector<PlacedMesh>& target = is_inner ? groups[0].added : groups[0].removed;
  for (const MeshPtr& bar : bars) {
    target.push_back({.mesh = bar, .transform = back, .is_traced = false});
  }
  SolidMesh made = Combined(groups, BooleanOperation::kMerge, progress);
  std::vector<TriangleSource> sources(made.origins.size());
  for (std::size_t i = 0; i < sources.size(); ++i) {
    if (const SolidTriangle& origin = made.origins[i]; origin.mesh == 0) {
      sources[i] = result.sources.empty() ? TriangleSource{origin.triangle, true}
                                          : result.sources[origin.triangle];
    }
  }
  result = {std::move(made.mesh), std::move(sources)};
}

}  // namespace

std::variant<RoundedEdges, RoundEdgesError> RoundEdges(const SharpEdges& edges,
                                                       std::span<const std::uint32_t> chosen,
                                                       const EdgeShape& shape, MemoryBudget& memory,
                                                       SolidProgress& progress) {
  std::map<std::uint32_t, std::uint32_t> first_numbers;
  try {
    std::vector<std::uint32_t> too_sharp;
    for (const std::uint32_t number : chosen) {
      constexpr double kSharpest = 165;
      if (edges.edges()[number].bend_degrees > kSharpest) {
        too_sharp.push_back(number);
      }
    }
    if (!too_sharp.empty()) {
      return RoundEdgesError{.kind = Kind::kTooSharp, .edges = std::move(too_sharp)};
    }
    if (chosen.empty() || !(shape.size_mm > 0)) {
      return RoundEdgesError{.kind = Kind::kFailed};
    }
    std::map<std::pair<std::size_t, bool>, std::vector<Wanted>> steps;
    for (const Wanted& wanted : InOrder(edges, chosen)) {
      steps[{wanted.turn, !wanted.is_inner}].push_back(wanted);
    }
    RoundedEdges result{.mesh = edges.mesh(), .sources = {}};
    for (const auto& [step, wanted] : steps) {
      const bool is_inner = !step.second;
      std::vector<std::uint32_t> numbers;
      if (result.mesh == edges.mesh()) {
        for (const Wanted& one : wanted) {
          numbers.push_back(one.number);
          first_numbers[one.number] = one.number;
        }
        RoundSome(edges, numbers, is_inner, shape, progress, result);
        continue;
      }
      const auto now = SharpEdges::Find(result.mesh, edges.to_world(), memory);
      if (!now) {
        return RoundEdgesError{.kind = Kind::kFailed};
      }
      first_numbers = FindAgain(*now, wanted, result.sources);
      for (const auto& [number, first] : first_numbers) {
        numbers.push_back(number);
      }
      if (!numbers.empty()) {
        RoundSome(*now, numbers, is_inner, shape, progress, result);
      }
    }
    return result;
  } catch (const Failure& failure) {
    RoundEdgesError error = failure.error;
    for (std::uint32_t& edge : error.edges) {
      edge = first_numbers.at(edge);
    }
    return error;
  } catch (const std::bad_alloc&) {
    throw;
  } catch (const std::exception&) {
    return RoundEdgesError{.kind = Kind::kFailed};
  }
}

}  // namespace mulciber
