#include "core/document/paint_tree.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>

namespace mulciber {
namespace {

Vec3f Middle(const Vec3f& a, const Vec3f& b) { return ToFloat((ToDouble(a) + ToDouble(b)) * 0.5); }
Vec3d Middle(const Vec3d& a, const Vec3d& b) { return (a + b) * 0.5; }

template <typename Point>
using CornersOf = std::array<Point, 3>;

// The smaller triangles, in the order in which they are written, which is from the last to the
// first. `special` is the corner that the others are counted from.
template <typename Point>
std::vector<CornersOf<Point>> Divided(const CornersOf<Point>& corners, unsigned split_sides,
                                      std::size_t special) {
  const Point& a = corners.at(special);
  const Point& b = corners.at((special + 1) % 3);
  const Point& c = corners.at((special + 2) % 3);
  const Point ab = Middle(a, b);
  const Point bc = Middle(b, c);
  const Point ca = Middle(c, a);
  if (split_sides == 1) {
    return {{bc, c, a}, {a, b, bc}};
  }
  if (split_sides == 2) {
    return {{b, c, ca}, {ab, b, ca}, {a, ab, ca}};
  }
  return {{ab, bc, ca}, {bc, c, ca}, {ab, b, bc}, {a, ab, ca}};
}

class Reader {
 public:
  explicit Reader(std::string_view text) : text_(text) {}

  bool Read(const CornersOf<Vec3f>& corners, int depth, std::vector<PaintPiece>& pieces) {
    constexpr int kMaxDepth = 40;
    const std::optional<unsigned> digit = NextDigit();
    if (!digit || depth > kMaxDepth) {
      return false;
    }
    const unsigned split_sides = *digit & 3U;
    const unsigned high = *digit >> 2U;
    if (split_sides == 0) {
      const std::optional<std::size_t> state = high == 3 ? LongState() : high;
      if (!state) {
        return false;
      }
      pieces.push_back({corners, *state});
      return true;
    }
    if (high > 2) {
      return false;
    }
    return std::ranges::all_of(
        Divided(corners, split_sides, high),
        [&](const CornersOf<Vec3f>& part) { return Read(part, depth + 1, pieces); });
  }

  // From right to left.
  std::optional<unsigned> NextDigit() {
    if (text_.empty()) {
      return std::nullopt;
    }
    const char c = text_.back();
    text_.remove_suffix(1);
    if (c >= '0' && c <= '9') {
      return static_cast<unsigned>(c - '0');
    }
    if (c >= 'A' && c <= 'F') {
      return static_cast<unsigned>(c - 'A') + 10;
    }
    if (c >= 'a' && c <= 'f') {
      return static_cast<unsigned>(c - 'a') + 10;
    }
    return std::nullopt;
  }

  // What follows a digit that says that the state doesn't fit into it.
  std::optional<std::size_t> LongState() {
    std::size_t state = 3;
    while (const std::optional<unsigned> digit = NextDigit()) {
      state += *digit;
      if (*digit != 15) {
        return state;
      }
    }
    return std::nullopt;
  }

 private:
  std::string_view text_;
};

// Takes the digits in the order in which they are read.
class Writer {
 public:
  void AddState(std::size_t state) {
    if (state < 3) {
      AddDigit(static_cast<unsigned>(state) << 2U);
      return;
    }
    AddDigit(12);
    for (state -= 3; state >= 15; state -= 15) {
      AddDigit(15);
    }
    AddDigit(static_cast<unsigned>(state));
  }

  void AddDivision(unsigned split_sides, std::size_t special) {
    AddDigit((static_cast<unsigned>(special) << 2U) | split_sides);
  }

  std::string Finish() && {
    std::ranges::reverse(text_);
    return std::move(text_);
  }

 private:
  void AddDigit(unsigned digit) {
    constexpr std::string_view kDigits = "0123456789ABCDEF";
    text_.push_back(kDigits.at(digit));
  }

  std::string text_;
};

constexpr int kMostLevels = 40;

std::optional<PaintNode> ReadNode(Reader& reader, int depth) {
  const std::optional<unsigned> digit = reader.NextDigit();
  if (!digit || depth > kMostLevels) {
    return std::nullopt;
  }
  PaintNode node;
  node.split_sides = *digit & 3U;
  const unsigned high = *digit >> 2U;
  if (node.split_sides == 0) {
    const std::optional<std::size_t> state = high == 3 ? reader.LongState() : high;
    if (!state) {
      return std::nullopt;
    }
    node.state = *state;
    return node;
  }
  if (high > 2) {
    return std::nullopt;
  }
  node.special = high;
  node.parts.reserve(node.split_sides + 1);
  for (unsigned i = 0; i <= node.split_sides; ++i) {
    std::optional<PaintNode> part = ReadNode(reader, depth + 1);
    if (!part) {
      return std::nullopt;
    }
    node.parts.push_back(*std::move(part));
  }
  return node;
}

void WriteNode(const PaintNode& node, Writer& writer) {
  if (node.parts.empty()) {
    writer.AddState(node.state);
    return;
  }
  writer.AddDivision(node.split_sides, node.special);
  for (const PaintNode& part : node.parts) {
    WriteNode(part, writer);
  }
}

void PaintNodeInside(PaintNode& node, const CornersOf<Vec3d>& corners, const PaintArea& area,
                     int depth) {
  // Such a small piece can't be seen, whatever `relation` says.
  constexpr int kMostNewLevels = 20;
  if (node.parts.empty() && node.state == area.state) {
    return;
  }
  const PaintArea::Relation relation = area.relation(corners);
  if (relation == PaintArea::Relation::kOutside) {
    return;
  }
  if (relation == PaintArea::Relation::kInside) {
    node = {.state = area.state, .parts = {}};
    return;
  }
  if (node.parts.empty()) {
    if (depth >= kMostNewLevels) {
      return;
    }
    const PaintNode same = {.state = node.state, .parts = {}};
    node = {.split_sides = 3, .parts = std::vector<PaintNode>(4, same)};
  }
  const auto divided = Divided(corners, node.split_sides, node.special);
  for (std::size_t i = 0; i < divided.size(); ++i) {
    PaintNodeInside(node.parts[i], divided[i], area, depth + 1);
  }
  const PaintNode& first = node.parts.front();
  const auto is_same = [&first](const PaintNode& part) {
    return part.parts.empty() && part.state == first.state;
  };
  if (std::ranges::all_of(node.parts, is_same)) {
    node = {.state = first.state, .parts = {}};
  }
}

double Side(const Vec3d& a, const Vec3d& b, const Vec3d& p) {
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

// The area that two triangles in the plane share. The second is counterclockwise.
double SharedArea(const CornersOf<Vec3d>& first, const CornersOf<Vec3d>& second) {
  std::array<Vec3d, 12> outline;
  std::array<Vec3d, 12> next;
  std::size_t count = 3;
  std::ranges::copy(first, outline.begin());
  for (std::size_t side = 0; side < 3 && count > 0; ++side) {
    const Vec3d& a = second.at(side);
    const Vec3d& b = second.at((side + 1) % 3);
    std::size_t next_count = 0;
    for (std::size_t i = 0; i < count; ++i) {
      const Vec3d& from = outline.at(i);
      const Vec3d& to = outline.at((i + 1) % count);
      const double from_side = Side(a, b, from);
      const double to_side = Side(a, b, to);
      if (from_side >= 0) {
        next.at(next_count++) = from;
      }
      if ((from_side > 0 && to_side < 0) || (from_side < 0 && to_side > 0)) {
        next.at(next_count++) = from + (to - from) * (from_side / (from_side - to_side));
      }
    }
    std::swap(outline, next);
    count = next_count;
  }
  double doubled = 0;
  for (std::size_t i = 2; i < count; ++i) {
    doubled += Side(outline[0], outline.at(i - 1), outline.at(i));
  }
  return std::abs(doubled) / 2;
}

using Box = PaintCopier::Box;
using Area = PaintCopier::Area;

Box BoxOf(const CornersOf<Vec3d>& corners) {
  const auto [low_x, high_x] = std::minmax({corners[0].x, corners[1].x, corners[2].x});
  const auto [low_y, high_y] = std::minmax({corners[0].y, corners[1].y, corners[2].y});
  return {low_x, low_y, high_x, high_y};
}

// Writes the painting of one new triangle.
class Copying {
 public:
  Copying(std::span<const Area> areas, double finest) : finest_(finest), areas_(areas) {}

  std::string Copy(const PaintTarget& target) && {
    std::vector<std::uint32_t> all(areas_.size());
    std::iota(all.begin(), all.end(), 0U);
    Add(target, all, 0);
    return std::move(writer_).Finish();
  }

 private:
  struct Found {
    std::size_t state = 0;  // Of the largest area.
    double others = 0;      // The area of all other states, in the units of the new mesh.
    std::vector<std::uint32_t> touching;
  };

  Found Look(const PaintTarget& target, std::span<const std::uint32_t> candidates) const {
    Found found;
    const Box box = BoxOf(target.places);
    std::vector<std::pair<std::size_t, double>> states;
    double total = 0;
    for (const std::uint32_t i : candidates) {
      const Area& area = areas_[i];
      if (area.box.low_x > box.high_x || box.low_x > area.box.high_x ||
          area.box.low_y > box.high_y || box.low_y > area.box.high_y) {
        continue;
      }
      const double shared = SharedArea(target.places, area.corners);
      if (shared <= 0) {
        continue;
      }
      found.touching.push_back(i);
      total += shared;
      const auto known =
          std::ranges::find(states, area.state, &std::pair<std::size_t, double>::first);
      if (known == states.end()) {
        states.emplace_back(area.state, shared);
      } else {
        known->second += shared;
      }
    }
    const double whole = std::abs(Side(target.places[0], target.places[1], target.places[2])) / 2;
    if (states.empty() || whole <= 0) {
      found.state = Nearest(target, candidates);
      return found;
    }
    const auto largest =
        std::ranges::max_element(states, {}, &std::pair<std::size_t, double>::second);
    found.state = largest->first;
    const Vec3d& a = target.corners[0];
    const double size = Length(Cross(target.corners[1] - a, target.corners[2] - a)) / 2;
    found.others = (total - largest->second) / whole * size;
    return found;
  }

  std::size_t Nearest(const PaintTarget& target, std::span<const std::uint32_t> candidates) const {
    const Vec3d middle = (target.places[0] + target.places[1] + target.places[2]) * (1.0 / 3);
    double least = std::numeric_limits<double>::infinity();
    std::size_t state = 0;
    for (const std::uint32_t i : candidates) {
      const CornersOf<Vec3d>& corners = areas_[i].corners;
      // How far outside it is. Not positive if it is inside.
      double outside = -std::numeric_limits<double>::infinity();
      for (std::size_t side = 0; side < 3; ++side) {
        const Vec3d& from = corners.at(side);
        const Vec3d& to = corners.at((side + 1) % 3);
        outside = std::max(outside, -Side(from, to, middle) / Length(to - from));
      }
      if (outside < least) {
        least = outside;
        state = areas_[i].state;
      }
    }
    return state;
  }

  bool IsAlike(const Found& found) const { return found.others <= finest_ * finest_ / 4; }

  static std::vector<PaintTarget> Parts(const PaintTarget& target, unsigned split_sides,
                                        std::size_t special) {
    const auto places = Divided(target.places, split_sides, special);
    const auto corners = Divided(target.corners, split_sides, special);
    std::vector<PaintTarget> result;
    result.reserve(places.size());
    for (std::size_t i = 0; i < places.size(); ++i) {
      result.push_back({places[i], corners[i]});
    }
    return result;
  }

  // Divides it once, if that is all it needs.
  bool AddSimple(const PaintTarget& target, std::span<const std::uint32_t> candidates) {
    for (const unsigned split_sides : {1U, 2U}) {
      for (std::size_t special = 0; special < 3; ++special) {
        std::vector<std::size_t> states;
        for (const PaintTarget& part : Parts(target, split_sides, special)) {
          const Found found = Look(part, candidates);
          if (!IsAlike(found)) {
            break;
          }
          states.push_back(found.state);
        }
        if (states.size() == split_sides + 1) {
          writer_.AddDivision(split_sides, special);
          for (const std::size_t state : states) {
            writer_.AddState(state);
          }
          return true;
        }
      }
    }
    return false;
  }

  void Add(const PaintTarget& target, std::span<const std::uint32_t> candidates, int depth) {
    constexpr int kMaxDepth = 16;
    const Found found = Look(target, candidates);
    const auto& corners = target.corners;
    const double longest =
        std::max({Length(corners[1] - corners[0]), Length(corners[2] - corners[1]),
                  Length(corners[0] - corners[2])});
    if (IsAlike(found) || longest <= finest_ || depth >= kMaxDepth) {
      writer_.AddState(found.state);
      return;
    }
    if (AddSimple(target, found.touching)) {
      return;
    }
    writer_.AddDivision(3, 0);
    for (const PaintTarget& part : Parts(target, 3, 0)) {
      Add(part, found.touching, depth + 1);
    }
  }

  double finest_;
  std::span<const Area> areas_;
  Writer writer_;
};

}  // namespace

bool ReadPaint(std::string_view text, const std::array<Vec3f, 3>& corners,
               std::vector<PaintPiece>& pieces) {
  return Reader(text).Read(corners, 0, pieces);
}

std::string WholePaint(std::size_t state) {
  Writer writer;
  writer.AddState(state);
  return std::move(writer).Finish();
}

std::string TurnedPaint(std::string_view text, std::size_t first, std::size_t unpainted) {
  Reader reader(text);
  Writer writer;
  bool is_root = true;
  // The order of the digits stays, so there is no need to follow the tree.
  while (const std::optional<unsigned> digit = reader.NextDigit()) {
    const unsigned split_sides = *digit & 3U;
    const std::size_t high = *digit >> 2U;
    if (split_sides != 0) {
      writer.AddDivision(split_sides, is_root ? (high + 3 - first) % 3 : high);
    } else {
      const std::size_t state = high == 3 ? reader.LongState().value_or(0) : high;
      writer.AddState(state == 0 ? unpainted : state);
    }
    is_root = false;
  }
  return std::move(writer).Finish();
}

std::string RenumberedPaint(std::string_view text,
                            const std::function<std::size_t(std::size_t)>& new_state) {
  Reader reader(text);
  Writer writer;
  while (const std::optional<unsigned> digit = reader.NextDigit()) {
    const unsigned split_sides = *digit & 3U;
    const std::size_t high = *digit >> 2U;
    if (split_sides != 0) {
      writer.AddDivision(split_sides, high);
    } else {
      writer.AddState(new_state(high == 3 ? reader.LongState().value_or(0) : high));
    }
  }
  return std::move(writer).Finish();
}

bool IsDivided(std::string_view text) { return Reader(text).NextDigit().value_or(0) % 4 != 0; }

std::optional<PaintNode> ReadPaintNode(std::string_view text) {
  Reader reader(text);
  return ReadNode(reader, 0);
}

std::string WritePaintNode(const PaintNode& node) {
  Writer writer;
  WriteNode(node, writer);
  return std::move(writer).Finish();
}

void PaintInside(PaintNode& node, const std::array<Vec3d, 3>& corners, const PaintArea& area) {
  PaintNodeInside(node, corners, area, 0);
}

PaintCopier::PaintCopier(std::span<const PaintPiece> pieces) {
  areas_.reserve(pieces.size());
  for (const PaintPiece& piece : pieces) {
    const CornersOf<Vec3d> corners = {ToDouble(piece.corners[0]), ToDouble(piece.corners[1]),
                                      ToDouble(piece.corners[2])};
    areas_.push_back({corners, BoxOf(corners), piece.state});
  }
}

std::string PaintCopier::Copy(const PaintTarget& target, double finest) const {
  return Copying(areas_, finest).Copy(target);
}

}  // namespace mulciber
