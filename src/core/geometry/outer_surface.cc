#include "core/geometry/outer_surface.h"

#include <manifold/polygon.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <mutex>
#include <numbers>
#include <numeric>
#include <optional>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/parallel.h"
#include "core/geometry/tidy_cuts.h"

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

using Pair = std::array<std::uint32_t, 2>;

// All corners are moved at random by at most this part of the size of the surface, which is about
// what files round. So no corner lies exactly on another face, and there are no special cases.
constexpr double kShake = 2e-7;

// Shorter edges mean nothing, for the same reason.
constexpr double kTidy = 1e-6;

// More crossings than can be sorted out.
struct TooMany {};

// What a cut needs until the end, with its points and the scraps of its faces.
constexpr std::uint64_t kCutBytes = 1000;

// Something still was too close to call. Another try moves the corners in another way.
struct Undecided {};

std::uint64_t KeyOf(std::uint32_t a, std::uint32_t b) { return (std::uint64_t{a} << 32) | b; }
std::uint64_t EdgeKey(std::uint32_t a, std::uint32_t b) {
  return KeyOf(std::min(a, b), std::max(a, b));
}

// From -1 to 1, and always the same for the same number.
double Random(std::uint64_t number) {
  number += 0x9E3779B97F4A7C15U;
  number = (number ^ (number >> 30)) * 0xBF58476D1CE4E5B9U;
  number = (number ^ (number >> 27)) * 0x94D049BB133111EBU;
  number ^= number >> 31;
  return static_cast<double>(number >> 11) * 0x1p-52 - 1;
}

// On which side of the triangle a, b, c the point d is: positive for its back. Six times the volume
// between them.
double SideOf(const Vec3d& a, const Vec3d& b, const Vec3d& c, const Vec3d& d) {
  const Vec3d ad = a - d;
  const Vec3d bd = b - d;
  const Vec3d cd = c - d;
  const double result = Dot(ad, Cross(bd, cd));
  const double size = std::abs(ad.x) * (std::abs(bd.y * cd.z) + std::abs(bd.z * cd.y)) +
                      std::abs(ad.y) * (std::abs(bd.z * cd.x) + std::abs(bd.x * cd.z)) +
                      std::abs(ad.z) * (std::abs(bd.x * cd.y) + std::abs(bd.y * cd.x));
  if (std::abs(result) <= 1e-15 * size) {
    throw Undecided();
  }
  return result;
}

struct Point2 {
  double x = 0;
  double y = 0;
};

double Turn(const Point2& a, const Point2& b, const Point2& c) {
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

class Cutter {
 public:
  Cutter(const Mesh& mesh, std::span<const std::uint32_t> surface, bool is_inside_out,
         std::uint64_t attempt, MemoryBudget& memory, const std::function<void()>& check)
      : mesh_(mesh),
        surface_(surface),
        is_inside_out_(is_inside_out),
        memory_(memory),
        check_(check),
        faces_(memory),
        places_(mesh.vertices().size(), memory) {
    Box box;
    faces_.reserve(surface.size());
    for (const std::uint32_t triangle : surface) {
      Triangle face = mesh.triangles()[triangle];
      if (is_inside_out) {
        std::swap(face[1], face[2]);
      }
      faces_.push_back(face);
      for (const std::uint32_t corner : face) {
        box.Add(mesh.vertices()[corner]);
      }
    }
    // Near the middle, numbers are the most exact.
    const Vec3d low = {box.minimum[0], box.minimum[1], box.minimum[2]};
    const Vec3d high = {box.maximum[0], box.maximum[1], box.maximum[2]};
    middle_ = (low + high) * 0.5;
    size_ = Length(high - low);
    const double shake = kShake * size_;
    for (std::uint64_t i = 0; i < places_.size(); ++i) {
      const std::uint64_t number = (attempt << 40) + i * 3;
      places_[i] = ToDouble(mesh.vertices()[i]) - middle_ +
                   Vec3d{Random(number), Random(number + 1), Random(number + 2)} * shake;
    }
  }

  std::optional<OuterSurface> Run() {
    FindCuts();
    check_();
    FindTriplePoints();
    CutFaces();
    check_();
    return Collect();
  }

 private:
  // Where an edge goes through a face.
  struct Hit {
    Pair edge = {};  // The smaller number first.
    std::uint32_t face = 0;
    double place = 0;  // Along the edge, from 0 to 1.
  };

  // The line in which two faces cross.
  struct Cut {
    Pair faces = {};
    Pair ends = {};
    std::vector<std::uint32_t> between = {};  // Where other faces cross it, in order.
  };

  // What Cross() finds: up to two hits, or one and the corner that both faces have.
  struct Crossing {
    Pair faces = {};
    std::array<Hit, 2> hits = {};
    std::size_t hit_count = 0;  // More than there is room for if something is wrong.
    std::uint32_t corner = kNone;
  };

  // A part of a face, between cuts. One that has no cuts is a single piece.
  struct Piece {
    std::uint32_t face = 0;
    std::vector<Triangle> triangles = {};  // Empty for the whole face.
  };

  const Vec3d& PlaceOf(std::uint32_t point) const { return places_[point]; }

  void TestEdge(std::uint32_t from, std::uint32_t to, std::uint32_t face, Crossing& found) const {
    const Pair edge = {std::min(from, to), std::max(from, to)};
    const Triangle& f = faces_[face];
    const Vec3d& a = PlaceOf(f[0]);
    const Vec3d& b = PlaceOf(f[1]);
    const Vec3d& c = PlaceOf(f[2]);
    const Vec3d& start = PlaceOf(edge[0]);
    const Vec3d& end = PlaceOf(edge[1]);
    const double start_side = SideOf(a, b, c, start);
    const double end_side = SideOf(a, b, c, end);
    if ((start_side > 0) == (end_side > 0)) {
      return;
    }
    const bool is_left = SideOf(start, end, a, b) > 0;
    if ((SideOf(start, end, b, c) > 0) != is_left || (SideOf(start, end, c, a) > 0) != is_left) {
      return;
    }
    if (found.hit_count < found.hits.size()) {
      found.hits.at(found.hit_count) = {edge, face, start_side / (start_side - end_side)};
    }
    ++found.hit_count;
  }

  std::optional<Crossing> CrossingOf(std::uint32_t a, std::uint32_t b) const {
    Crossing result{.faces = {a, b}};
    for (const std::uint32_t corner : faces_[a]) {
      if (std::ranges::find(faces_[b], corner) != faces_[b].end()) {
        if (result.corner != kNone) {
          return std::nullopt;  // Neighbors.
        }
        result.corner = corner;
      }
    }
    for (const auto& [face, other] : {Pair{a, b}, Pair{b, a}}) {
      const Triangle& f = faces_[face];
      for (std::size_t i = 0; i < 3; ++i) {
        const std::uint32_t from = f[i];
        const std::uint32_t to = f[(i + 1) % 3];
        if (from != result.corner && to != result.corner) {
          TestEdge(from, to, other, result);
        }
      }
    }
    if (result.hit_count == 0) {
      return std::nullopt;
    }
    if (result.hit_count != (result.corner == kNone ? 2U : 1U)) {
      throw Undecided();
    }
    return result;
  }

  void FindCuts() {
    std::vector<Box> boxes(faces_.size());
    // Boxes have less exact numbers.
    const auto margin = static_cast<float>(size_ * 1e-6);
    for (std::size_t i = 0; i < faces_.size(); ++i) {
      for (const std::uint32_t corner : faces_[i]) {
        const Vec3f place = ToFloat(PlaceOf(corner));
        boxes[i].Add(Vec3f{place.x - margin, place.y - margin, place.z - margin});
        boxes[i].Add(Vec3f{place.x + margin, place.y + margin, place.z + margin});
      }
    }
    tree_.emplace(boxes);
    // A surface that lies in many layers can have hundreds for each triangle. No outside could be
    // told from the scraps, and there wouldn't be enough time or memory for them.
    constexpr std::size_t kAlwaysAllowed = 10'000;
    const std::size_t most = kAlwaysAllowed + faces_.size();
    BudgetVector<Crossing> found(memory_);
    std::mutex mutex;
    ForEachInParallel(
        faces_.size(),
        [&](std::size_t number) {
          const auto a = static_cast<std::uint32_t>(number);
          tree_->ForEachMeeting(boxes[a], [&](std::uint32_t b) {
            if (a < b) {
              if (auto crossing = CrossingOf(a, b)) {
                const std::lock_guard lock(mutex);
                if (found.size() == most) {
                  throw TooMany();
                }
                found.push_back(*crossing);
              }
            }
          });
        },
        [this](double) { check_(); });
    std::ranges::sort(found, {}, &Crossing::faces);
    cut_memory_.emplace(memory_, found.size() * kCutBytes);

    // Both faces beside an edge find the same hit.
    std::map<std::tuple<Pair, std::uint32_t>, std::uint32_t> points;
    cuts_.reserve(found.size());
    for (const Crossing& crossing : found) {
      Cut cut{.faces = crossing.faces, .ends = {crossing.corner, crossing.corner}};
      for (std::size_t i = 0; i < crossing.hit_count; ++i) {
        const Hit& hit = crossing.hits.at(i);
        const auto next = static_cast<std::uint32_t>(places_.size());
        const auto [known, is_new] = points.try_emplace({hit.edge, hit.face}, next);
        if (is_new) {
          const Vec3d start = PlaceOf(hit.edge[0]);
          places_.push_back(start + (PlaceOf(hit.edge[1]) - start) * hit.place);
          on_edges_[KeyOf(hit.edge[0], hit.edge[1])].emplace_back(hit.place, next);
        }
        cut.ends.at(i) = known->second;
      }
      const auto number = static_cast<std::uint32_t>(cuts_.size());
      cut_numbers_[KeyOf(cut.faces[0], cut.faces[1])] = number;
      for (const std::uint32_t face : cut.faces) {
        cuts_of_[face].push_back(number);
      }
      cuts_.push_back(std::move(cut));
    }
    for (auto& [edge, hits] : on_edges_) {
      std::ranges::sort(hits);
    }
  }

  // Three faces can meet in a point inside all of them. Then each of their three lines goes through
  // it.
  void FindTriplePoints() {
    for (const auto& [face, numbers] : cuts_of_) {
      check_();
      const View view = ViewOf(face);
      for (std::size_t i = 0; i < numbers.size(); ++i) {
        const std::uint32_t second = OtherFace(cuts_[numbers[i]], face);
        if (second < face) {
          continue;  // Found from the face with the smallest number.
        }
        for (std::size_t j = i + 1; j < numbers.size(); ++j) {
          const std::uint32_t third = OtherFace(cuts_[numbers[j]], face);
          if (third < face) {
            continue;
          }
          const auto last = cut_numbers_.find(EdgeKey(second, third));
          if (last == cut_numbers_.end()) {
            continue;
          }
          const Pair& a = cuts_[numbers[i]].ends;
          const Pair& b = cuts_[numbers[j]].ends;
          if (a[0] == b[0] || a[0] == b[1] || a[1] == b[0] || a[1] == b[1]) {
            continue;
          }
          const Point2 a0 = view.Of(PlaceOf(a[0]));
          const Point2 a1 = view.Of(PlaceOf(a[1]));
          const Point2 b0 = view.Of(PlaceOf(b[0]));
          const Point2 b1 = view.Of(PlaceOf(b[1]));
          const double from = Turn(b0, b1, a0);
          const double to = Turn(b0, b1, a1);
          if ((from > 0) == (to > 0) || (Turn(a0, a1, b0) > 0) == (Turn(a0, a1, b1) > 0)) {
            continue;
          }
          const auto point = static_cast<std::uint32_t>(places_.size());
          const Vec3d start = PlaceOf(a[0]);
          places_.push_back(start + (PlaceOf(a[1]) - start) * (from / (from - to)));
          for (const std::uint32_t cut : {numbers[i], numbers[j], last->second}) {
            cuts_[cut].between.push_back(point);
          }
        }
      }
    }
    for (Cut& cut : cuts_) {
      const Vec3d start = PlaceOf(cut.ends[0]);
      const Vec3d along = PlaceOf(cut.ends[1]) - start;
      std::ranges::sort(cut.between, {},
                        [&](std::uint32_t point) { return Dot(PlaceOf(point) - start, along); });
    }
  }

  static std::uint32_t OtherFace(const Cut& cut, std::uint32_t face) {
    return cut.faces[0] == face ? cut.faces[1] : cut.faces[0];
  }

  // A face seen from its front, along the axis that it faces the most.
  struct View {
    std::size_t axis = 0;
    bool is_turned = false;

    Point2 Of(const Vec3d& p) const {
      const std::array<double, 3> all = {p.x, p.y, p.z};
      const Point2 result = {all.at((axis + 1) % 3), all.at((axis + 2) % 3)};
      return is_turned ? Point2{result.y, result.x} : result;
    }
  };

  Vec3d NormalOf(std::uint32_t face) const {
    const Triangle& f = faces_[face];
    return Cross(PlaceOf(f[1]) - PlaceOf(f[0]), PlaceOf(f[2]) - PlaceOf(f[0]));
  }

  View ViewOf(std::uint32_t face) const {
    const Vec3d normal = NormalOf(face);
    const std::array<double, 3> all = {normal.x, normal.y, normal.z};
    View result;
    for (std::size_t i = 1; i < 3; ++i) {
      if (std::abs(all.at(i)) > std::abs(all.at(result.axis))) {
        result.axis = i;
      }
    }
    result.is_turned = all.at(result.axis) < 0;
    return result;
  }

  // The points from one corner to another, without the last one.
  void AddEdge(std::uint32_t from, std::uint32_t to, std::vector<std::uint32_t>& points) const {
    points.push_back(from);
    const auto found = on_edges_.find(EdgeKey(from, to));
    if (found == on_edges_.end()) {
      return;
    }
    const auto first = static_cast<std::ptrdiff_t>(points.size());
    for (const auto& [place, point] : found->second) {
      points.push_back(point);
    }
    if (from > to) {
      std::reverse(points.begin() + first, points.end());
    }
  }

  // The lines on a face, which divide it into pieces.
  class Drawing {
   public:
    explicit Drawing(const View& view) : view_(view) {}

    // Only the side to the left of a line counts, seen from its start.
    void AddSide(std::uint32_t from, std::uint32_t to, const Vec3d& from_place,
                 const Vec3d& to_place) {
      const std::uint32_t a = NodeOf(from, from_place);
      const std::uint32_t b = NodeOf(to, to_place);
      nodes_[a].leaving.push_back(static_cast<std::uint32_t>(sides_.size()));
      sides_.push_back({a, b});
      Join(a, b);
    }

    // Each polygon has its outline first, and then its holes.
    std::vector<manifold::PolygonsIdx> Polygons() {
      std::vector<std::vector<std::uint32_t>> outlines;
      std::vector<std::vector<std::uint32_t>> holes;
      std::vector<bool> is_done(sides_.size());
      for (std::uint32_t first = 0; first < sides_.size(); ++first) {
        if (is_done[first]) {
          continue;
        }
        std::vector<std::uint32_t> loop;
        for (std::uint32_t side = first; !is_done[side]; side = NextOf(side)) {
          is_done[side] = true;
          loop.push_back(sides_[side][0]);
        }
        (AreaOf(loop) > 0 ? outlines : holes).push_back(std::move(loop));
      }
      std::vector<manifold::PolygonsIdx> result;
      result.reserve(outlines.size());
      for (const auto& outline : outlines) {
        result.push_back({ToPolygon(outline)});
      }
      for (const auto& hole : holes) {
        // In the smallest outline around it that isn't connected with it.
        std::size_t best = outlines.size();
        for (std::size_t i = 0; i < outlines.size(); ++i) {
          if (RootOf(outlines[i][0]) != RootOf(hole[0]) &&
              IsInside(nodes_[hole[0]].place, outlines[i]) &&
              (best == outlines.size() || AreaOf(outlines[i]) < AreaOf(outlines[best]))) {
            best = i;
          }
        }
        if (best == outlines.size()) {
          throw Undecided();
        }
        result[best].push_back(ToPolygon(hole));
      }
      return result;
    }

   private:
    struct Node {
      std::uint32_t point = 0;
      Point2 place = {};
      std::uint32_t root = 0;
      std::vector<std::uint32_t> leaving = {};
    };

    std::uint32_t NodeOf(std::uint32_t point, const Vec3d& place) {
      const auto next = static_cast<std::uint32_t>(nodes_.size());
      const auto [known, is_new] = numbers_.try_emplace(point, next);
      if (is_new) {
        nodes_.push_back({.point = point, .place = view_.Of(place), .root = next});
      }
      return known->second;
    }

    std::uint32_t RootOf(std::uint32_t node) const {
      while (nodes_[node].root != node) {
        node = nodes_[node].root;
      }
      return node;
    }

    void Join(std::uint32_t a, std::uint32_t b) { nodes_[RootOf(a)].root = RootOf(b); }

    double DirectionOf(std::uint32_t from, std::uint32_t to) const {
      const Point2& a = nodes_[from].place;
      const Point2& b = nodes_[to].place;
      return std::atan2(b.y - a.y, b.x - a.x);
    }

    // The next side around the piece to the left: the first one clockwise from the way back.
    std::uint32_t NextOf(std::uint32_t side) const {
      const auto [from, at] = sides_[side];
      const double back = DirectionOf(at, from);
      std::uint32_t best = kNone;
      double smallest = std::numeric_limits<double>::infinity();
      for (const std::uint32_t next : nodes_[at].leaving) {
        double turn = back - DirectionOf(at, sides_[next][1]);
        if (sides_[next][1] == from) {
          turn = 2 * std::numbers::pi;
        } else if (turn <= 0) {
          turn += 2 * std::numbers::pi;
        }
        if (turn < smallest) {
          smallest = turn;
          best = next;
        }
      }
      if (best == kNone) {
        throw Undecided();
      }
      return best;
    }

    double AreaOf(const std::vector<std::uint32_t>& loop) const {
      double area = 0;
      const Point2& first = nodes_[loop[0]].place;
      for (std::size_t i = 1; i + 1 < loop.size(); ++i) {
        area += Turn(first, nodes_[loop[i]].place, nodes_[loop[i + 1]].place);
      }
      return area;
    }

    bool IsInside(const Point2& point, const std::vector<std::uint32_t>& loop) const {
      bool result = false;
      for (std::size_t i = 0; i < loop.size(); ++i) {
        const Point2& a = nodes_[loop[i]].place;
        const Point2& b = nodes_[loop[(i + 1) % loop.size()]].place;
        if ((a.y > point.y) != (b.y > point.y) && (Turn(a, b, point) > 0) == (b.y > a.y)) {
          result = !result;
        }
      }
      return result;
    }

    manifold::SimplePolygonIdx ToPolygon(const std::vector<std::uint32_t>& loop) const {
      manifold::SimplePolygonIdx result;
      for (const std::uint32_t node : loop) {
        const Node& n = nodes_[node];
        result.push_back({{n.place.x, n.place.y}, static_cast<int>(n.point)});
      }
      return result;
    }

    View view_;
    std::vector<Node> nodes_;
    std::vector<Pair> sides_;
    std::unordered_map<std::uint32_t, std::uint32_t> numbers_;
  };

  // Faces with a cut in them or on their edges.
  std::vector<std::uint32_t> FacesToCut() const {
    std::vector<std::uint32_t> result;
    for (std::uint32_t i = 0; i < faces_.size(); ++i) {
      const Triangle& f = faces_[i];
      if (cuts_of_.contains(i) || on_edges_.contains(EdgeKey(f[0], f[1])) ||
          on_edges_.contains(EdgeKey(f[1], f[2])) || on_edges_.contains(EdgeKey(f[2], f[0]))) {
        result.push_back(i);
      }
    }
    return result;
  }

  std::vector<Piece> PiecesOf(std::uint32_t face) const {
    const Triangle& f = faces_[face];
    Drawing drawing(ViewOf(face));
    const auto add = [&](std::uint32_t from, std::uint32_t to) {
      drawing.AddSide(from, to, PlaceOf(from), PlaceOf(to));
    };
    std::vector<std::uint32_t> outline;
    for (std::size_t i = 0; i < 3; ++i) {
      AddEdge(f[i], f[(i + 1) % 3], outline);
    }
    for (std::size_t i = 0; i < outline.size(); ++i) {
      add(outline[i], outline[(i + 1) % outline.size()]);
    }
    if (const auto found = cuts_of_.find(face); found != cuts_of_.end()) {
      for (const std::uint32_t number : found->second) {
        const Cut& cut = cuts_[number];
        std::uint32_t last = cut.ends[0];
        for (const std::uint32_t point : cut.between) {
          add(last, point);
          add(point, last);
          last = point;
        }
        add(last, cut.ends[1]);
        add(cut.ends[1], last);
      }
    }
    std::vector<Piece> result;
    for (const manifold::PolygonsIdx& polygon : drawing.Polygons()) {
      Piece& piece = result.emplace_back(Piece{.face = face});
      for (const manifold::ivec3& t : manifold::TriangulateIdx(polygon)) {
        piece.triangles.push_back({static_cast<std::uint32_t>(t[0]),
                                   static_cast<std::uint32_t>(t[1]),
                                   static_cast<std::uint32_t>(t[2])});
      }
      if (piece.triangles.empty()) {
        throw Undecided();
      }
    }
    return result;
  }

  void CutFaces() {
    const std::vector<std::uint32_t> to_cut = FacesToCut();
    std::vector<std::vector<Piece>> pieces(to_cut.size());
    ForEachInParallel(
        to_cut.size(), [&](std::size_t i) { pieces[i] = PiecesOf(to_cut[i]); },
        [this](double) { check_(); });
    std::vector<bool> is_cut(faces_.size());
    for (std::size_t i = 0; i < to_cut.size(); ++i) {
      is_cut[to_cut[i]] = true;
      std::ranges::move(pieces[i], std::back_inserter(pieces_));
    }
    for (std::uint32_t i = 0; i < faces_.size(); ++i) {
      if (!is_cut[i]) {
        pieces_.push_back({.face = i});
      }
    }
  }

  template <typename Visit>
  void ForEachTriangle(const Piece& piece, const Visit& visit) const {
    if (piece.triangles.empty()) {
      visit(faces_[piece.face]);
    }
    for (const Triangle& triangle : piece.triangles) {
      visit(triangle);
    }
  }

  // How often the surface goes around the space in front of a piece. 0 is outside.
  int WindingBefore(const Piece& piece) const {
    Triangle largest = {};
    double area = -1;
    ForEachTriangle(piece, [&](const Triangle& t) {
      const Vec3d ab = PlaceOf(t[1]) - PlaceOf(t[0]);
      const Vec3d ac = PlaceOf(t[2]) - PlaceOf(t[0]);
      if (const double own = Length(Cross(ab, ac)); own > area) {
        area = own;
        largest = t;
      }
    });
    const Vec3d start =
        (PlaceOf(largest[0]) + PlaceOf(largest[1]) + PlaceOf(largest[2])) * (1.0 / 3);
    // Along an axis, so that the box around the ray is thin.
    const View view = ViewOf(piece.face);
    const Point2 seen = view.Of(start);
    const auto height_of = [&](const Vec3d& p) {
      const double height = std::array{p.x, p.y, p.z}.at(view.axis);
      return view.is_turned ? -height : height;
    };
    const Vec3f near_start = ToFloat(start);
    Box ray;
    ray.Add(near_start);
    (view.is_turned ? ray.minimum : ray.maximum).at(view.axis) =
        static_cast<float>(view.is_turned ? -2 * size_ : 2 * size_);
    int result = 0;
    const auto& tree = tree_;
    if (!tree) {
      return 0;
    }
    tree->ForEachMeeting(ray, [&](std::uint32_t face) {
      if (face == piece.face) {
        return;
      }
      const Triangle& f = faces_[face];
      const Point2 a = view.Of(PlaceOf(f[0]));
      const Point2 b = view.Of(PlaceOf(f[1]));
      const Point2 c = view.Of(PlaceOf(f[2]));
      const double ab = Turn(a, b, seen);
      const double bc = Turn(b, c, seen);
      const double ca = Turn(c, a, seen);
      const bool is_front = ab > 0;
      if ((bc > 0) != is_front || (ca > 0) != is_front) {
        return;
      }
      const double height = (height_of(PlaceOf(f[0])) * bc + height_of(PlaceOf(f[1])) * ca +
                             height_of(PlaceOf(f[2])) * ab) /
                            (ab + bc + ca);
      if (height > height_of(start)) {
        result += is_front ? 1 : -1;
      }
    });
    return result;
  }

  // Pieces that meet at an edge of the surface, and not at a cut, are on the same side of all else.
  std::vector<std::uint32_t> Regions() const {
    std::vector<std::uint32_t> roots(pieces_.size());
    std::iota(roots.begin(), roots.end(), 0U);
    const auto root_of = [&roots](std::uint32_t piece) {
      while (roots[piece] != piece) {
        roots[piece] = roots[roots[piece]];
        piece = roots[piece];
      }
      return piece;
    };
    // The parts of all edges, in the direction of the face on their left.
    BudgetVector<std::pair<std::uint64_t, std::uint32_t>> parts(memory_);
    std::vector<std::uint32_t> points;
    for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
      const Triangle& f = faces_[pieces_[i].face];
      if (pieces_[i].triangles.empty()) {
        for (std::size_t k = 0; k < 3; ++k) {
          parts.emplace_back(EdgeKey(f[k], f[(k + 1) % 3]), i);
        }
        continue;
      }
      std::set<std::uint64_t> own;
      ForEachTriangle(pieces_[i], [&](const Triangle& t) {
        for (std::size_t k = 0; k < 3; ++k) {
          own.insert(KeyOf(t[k], t[(k + 1) % 3]));
        }
      });
      points.clear();
      for (std::size_t k = 0; k < 3; ++k) {
        AddEdge(f[k], f[(k + 1) % 3], points);
      }
      for (std::size_t k = 0; k < points.size(); ++k) {
        const std::uint32_t from = points[k];
        const std::uint32_t to = points[(k + 1) % points.size()];
        if (own.contains(KeyOf(from, to))) {
          parts.emplace_back(EdgeKey(from, to), i);
        }
      }
    }
    std::ranges::sort(parts);
    if (parts.size() % 2 != 0) {
      throw Undecided();
    }
    for (std::size_t i = 0; i < parts.size(); i += 2) {
      if (parts[i].first != parts[i + 1].first ||
          (i + 2 < parts.size() && parts[i].first == parts[i + 2].first)) {
        throw Undecided();
      }
      roots[root_of(parts[i].second)] = root_of(parts[i + 1].second);
    }
    std::vector<std::uint32_t> result(pieces_.size());
    for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
      result[i] = root_of(i);
    }
    return result;
  }

  double AreaOf(const Piece& piece) const {
    double area = 0;
    ForEachTriangle(piece, [&](const Triangle& t) {
      area += Length(Cross(PlaceOf(t[1]) - PlaceOf(t[0]), PlaceOf(t[2]) - PlaceOf(t[0])));
    });
    return area;
  }

  std::optional<OuterSurface> Collect() const {
    const std::vector<std::uint32_t> regions = Regions();
    // The largest piece of each says where it is.
    std::vector<std::uint32_t> samples(pieces_.size(), kNone);
    std::vector<double> areas(pieces_.size());
    for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
      const double area = AreaOf(pieces_[i]);
      if (samples[regions[i]] == kNone || area > areas[regions[i]]) {
        samples[regions[i]] = i;
        areas[regions[i]] = area;
      }
    }
    std::vector<std::uint32_t> known;
    for (std::uint32_t i = 0; i < samples.size(); ++i) {
      if (samples[i] != kNone) {
        known.push_back(i);
      }
    }
    std::vector<std::uint8_t> is_kept(pieces_.size());
    ForEachInParallel(
        known.size(),
        [&](std::size_t i) {
          is_kept[known[i]] = WindingBefore(pieces_[samples[known[i]]]) == 0 ? 1 : 0;
        },
        [this](double) { check_(); });

    OuterSurface result(memory_);
    const std::size_t old_count = mesh_.vertices().size();
    const auto key_of = [](const Vec3f& p) { return std::tuple(p.x, p.y, p.z); };
    std::set<std::tuple<float, float, float>> used;
    for (const auto& [face, numbers] : cuts_of_) {
      for (const std::uint32_t corner : faces_[face]) {
        used.insert(key_of(mesh_.vertices()[corner]));
      }
    }
    for (std::size_t i = old_count; i < places_.size(); ++i) {
      Vec3f place = ToFloat(places_[i] + middle_);
      // Two points at the same place would count as one, and connect what is separate.
      while (!used.insert(key_of(place)).second) {
        place.x = std::nextafter(place.x, std::numeric_limits<float>::infinity());
      }
      result.new_vertices.push_back(place);
    }
    for (std::uint32_t i = 0; i < pieces_.size(); ++i) {
      if (is_kept[regions[i]] == 0) {
        continue;
      }
      const TriangleSource source = {surface_[pieces_[i].face], !pieces_[i].triangles.empty()};
      ForEachTriangle(pieces_[i], [&](Triangle t) {
        if (is_inside_out_) {
          std::swap(t[1], t[2]);
        }
        result.triangles.push_back(t);
        result.sources.push_back(source);
      });
    }
    TidyCuts(mesh_.vertices(), kTidy * size_, result);
    if (!IsClosed(result.triangles)) {
      throw Undecided();
    }
    return result;
  }

  // Each edge has as many faces in one direction as in the other.
  bool IsClosed(std::span<const Triangle> triangles) const {
    BudgetVector<std::pair<std::uint64_t, int>> edges(memory_);
    edges.reserve(triangles.size() * 3);
    for (const Triangle& t : triangles) {
      for (std::size_t i = 0; i < 3; ++i) {
        const std::uint32_t from = t[i];
        const std::uint32_t to = t[(i + 1) % 3];
        edges.emplace_back(EdgeKey(from, to), from < to ? 1 : -1);
      }
    }
    std::ranges::sort(edges);
    for (std::size_t i = 0; i < edges.size();) {
      int sum = 0;
      const std::uint64_t edge = edges[i].first;
      for (; i < edges.size() && edges[i].first == edge; ++i) {
        sum += edges[i].second;
      }
      if (sum != 0) {
        return false;
      }
    }
    return true;
  }

  const Mesh& mesh_;
  std::span<const std::uint32_t> surface_;
  bool is_inside_out_;
  MemoryBudget& memory_;
  const std::function<void()>& check_;
  BudgetVector<Triangle> faces_;  // Facing outward.
  // Of the vertices of the mesh, and then of new points.
  BudgetVector<Vec3d> places_;
  Vec3d middle_;
  double size_ = 0;
  std::optional<BoxTree> tree_;
  std::vector<Cut> cuts_;
  std::unordered_map<std::uint64_t, std::uint32_t> cut_numbers_;  // By their faces.
  std::map<std::uint32_t, std::vector<std::uint32_t>> cuts_of_;   // For each face.
  // The hits on each edge, in order, with their places along it.
  std::unordered_map<std::uint64_t, std::vector<std::pair<double, std::uint32_t>>> on_edges_;
  std::vector<Piece> pieces_;
  std::optional<MemoryClaim> cut_memory_;  // For all of the above that comes from cuts.
};

}  // namespace

std::optional<OuterSurface> KeepOutside(const Mesh& mesh, std::span<const std::uint32_t> surface,
                                        bool is_inside_out, MemoryBudget& memory,
                                        const std::function<void()>& check) {
  constexpr std::uint64_t kAttempts = 4;
  const MemoryClaim claim(memory, EstimateKeepOutsideBytes(surface.size()));
  for (std::uint64_t attempt = 0; attempt < kAttempts; ++attempt) {
    try {
      return Cutter(mesh, surface, is_inside_out, attempt, memory, check).Run();
    } catch (const Undecided&) {
      check();
    } catch (const TooMany&) {
      return std::nullopt;
    }
  }
  return std::nullopt;
}

std::uint64_t EstimateKeepOutsideBytes(std::size_t triangle_count) {
  // The boxes, the pieces, and what is found while pieces are joined into regions.
  return BoxTree::EstimateBytes(triangle_count) + std::uint64_t{triangle_count} * 72;
}

}  // namespace mulciber
