#include "core/view/colored_surface.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string_view>
#include <utility>

namespace mulciber {
namespace {

using Corners = std::array<Vec3f, 3>;

struct Piece {
  Corners corners;
  std::size_t state = 0;  // 0 is not painted, and k is filament k, counted from 1.
};

Vec3f Middle(const Vec3f& a, const Vec3f& b) { return ToFloat((ToDouble(a) + ToDouble(b)) * 0.5); }

// Reads the tree of one triangle. The notation is described in docs/file-formats.md.
class PaintReader {
 public:
  explicit PaintReader(std::string_view text) : text_(text) {}

  // Adds the pieces that the triangle is divided into. Returns false if the text makes no sense.
  bool Read(const Corners& corners, std::vector<Piece>& pieces) { return Read(corners, 0, pieces); }

 private:
  bool Read(const Corners& corners, int depth, std::vector<Piece>& pieces) {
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
    // Count the corners from the special one.
    const Vec3f& a = corners.at(high);
    const Vec3f& b = corners.at((high + 1) % 3);
    const Vec3f& c = corners.at((high + 2) % 3);
    const Vec3f ab = Middle(a, b);
    const Vec3f bc = Middle(b, c);
    const Vec3f ca = Middle(c, a);
    // In the order in which they are written, which is from the last to the first.
    if (split_sides == 1) {
      return ReadAll({{{bc, c, a}, {a, b, bc}}}, depth, pieces);
    }
    if (split_sides == 2) {
      return ReadAll({{{b, c, ca}, {ab, b, ca}, {a, ab, ca}}}, depth, pieces);
    }
    return ReadAll({{{ab, bc, ca}, {bc, c, ca}, {ab, b, bc}, {a, ab, ca}}}, depth, pieces);
  }

  bool ReadAll(const std::vector<Corners>& parts, int depth, std::vector<Piece>& pieces) {
    for (const Corners& part : parts) {
      if (!Read(part, depth + 1, pieces)) {
        return false;
      }
    }
    return true;
  }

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

  std::string_view text_;
};

class SurfaceBuilder {
 public:
  explicit SurfaceBuilder(const Mesh& mesh) : mesh_(mesh), first_(mesh.vertices().size(), kNone) {
    result_.vertices.reserve(mesh.vertices().size());
    next_.reserve(mesh.vertices().size());
    result_.triangles.reserve(mesh.triangles().size());
  }

  void Add(const Triangle& triangle, const std::array<Color, 3>& colors) {
    result_.triangles.push_back({Shared(triangle[0], colors[0]), Shared(triangle[1], colors[1]),
                                 Shared(triangle[2], colors[2])});
  }

  void Add(const Corners& corners, const Color& color) {
    const auto index = static_cast<std::uint32_t>(result_.vertices.size());
    for (const Vec3f& corner : corners) {
      result_.vertices.push_back({corner, color});
      next_.push_back(kNone);
    }
    result_.triangles.push_back({index, index + 1, index + 2});
  }

  ColoredSurface Finish() { return std::move(result_); }

 private:
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

  // The vertex of the mesh in this color. Vertices are only repeated where colors meet.
  std::uint32_t Shared(std::uint32_t vertex, const Color& color) {
    std::uint32_t* link = &first_[vertex];
    while (*link != kNone) {
      if (result_.vertices[*link].color == color) {
        return *link;
      }
      link = &next_[*link];
    }
    const auto index = static_cast<std::uint32_t>(result_.vertices.size());
    *link = index;
    result_.vertices.push_back({mesh_.vertices()[vertex], color});
    next_.push_back(kNone);
    return index;
  }

  const Mesh& mesh_;
  ColoredSurface result_;
  std::vector<std::uint32_t> first_;  // For each vertex of the mesh, one of its copies.
  std::vector<std::uint32_t> next_;   // For each copy, another of the same vertex.
};

const Color& ColorOf(const Piece& piece, std::span<const Color> filaments, const Color& base) {
  return piece.state > 0 && piece.state <= filaments.size() ? filaments[piece.state - 1] : base;
}

// Calls `add_triangle` with the number of a triangle and the colors of its corners, or
// `add_pieces` with the number and the pieces if painting divides it.
template <typename AddTriangle, typename AddPieces>
void ForEachTriangle(const Mesh& mesh, const SurfaceColors& colors, const Color& base,
                     std::span<const Color> filaments, const AddTriangle& add_triangle,
                     const AddPieces& add_pieces) {
  auto corners = colors.corners.begin();
  auto painted = colors.painted.begin();
  std::vector<Piece> pieces;
  for (std::size_t i = 0; i < mesh.triangles().size(); ++i) {
    const Triangle& triangle = mesh.triangles()[i];
    std::array<Color, 3> triangle_colors = {base, base, base};
    if (corners != colors.corners.end() && corners->triangle == i) {
      triangle_colors = corners->colors;
      ++corners;
    }
    if (painted != colors.painted.end() && painted->triangle == i) {
      const std::string_view text = colors.TextOf(*painted);
      ++painted;
      const Corners positions = {mesh.vertices()[triangle[0]], mesh.vertices()[triangle[1]],
                                 mesh.vertices()[triangle[2]]};
      pieces.clear();
      if (PaintReader(text).Read(positions, pieces)) {
        if (pieces.size() > 1) {
          add_pieces(i, pieces);
          continue;
        }
        if (pieces.front().state > 0) {
          triangle_colors.fill(ColorOf(pieces.front(), filaments, base));
        }
      }
    }
    add_triangle(i, triangle_colors);
  }
}

double AreaOf(const Corners& corners) {
  const Vec3d a = ToDouble(corners[0]);
  return Length(Cross(ToDouble(corners[1]) - a, ToDouble(corners[2]) - a)) / 2;
}

}  // namespace

ColoredSurface MakeColoredSurface(const Mesh& mesh, const SurfaceColors& colors,
                                  std::span<const Color> filaments, const Color& base) {
  SurfaceBuilder builder(mesh);
  ForEachTriangle(
      mesh, colors, base, filaments,
      [&](std::size_t i, const std::array<Color, 3>& triangle_colors) {
        builder.Add(mesh.triangles()[i], triangle_colors);
      },
      [&](std::size_t /*triangle*/, const std::vector<Piece>& pieces) {
        for (const Piece& piece : pieces) {
          builder.Add(piece.corners, ColorOf(piece, filaments, base));
        }
      });
  return builder.Finish();
}

CornerColors MakeCornerColors(const Mesh& mesh, const SurfaceColors& colors,
                              std::span<const Color> filaments, const Color& base) {
  CornerColors result;
  result.triangles.resize(mesh.triangles().size());
  ForEachTriangle(
      mesh, colors, base, filaments,
      [&](std::size_t i, const std::array<Color, 3>& triangle_colors) {
        result.triangles[i] = triangle_colors;
      },
      [&](std::size_t i, const std::vector<Piece>& pieces) {
        std::map<std::size_t, double> areas;
        for (const Piece& piece : pieces) {
          areas[piece.state] += AreaOf(piece.corners);
        }
        const auto largest =
            std::ranges::max_element(areas, {}, [](const auto& entry) { return entry.second; });
        result.triangles[i].fill(ColorOf({{}, largest->first}, filaments, base));
        result.is_approximate = result.is_approximate || areas.size() > 1;
      });
  return result;
}

}  // namespace mulciber
