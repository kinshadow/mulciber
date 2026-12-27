#include "core/view/colored_surface.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <string_view>
#include <utility>

#include "core/document/paint_tree.h"

namespace mulciber {
namespace {

using Corners = std::array<Vec3f, 3>;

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

const Color& ColorOf(const PaintPiece& piece, std::span<const Color> filaments, const Color& base) {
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
  std::vector<PaintPiece> pieces;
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
      if (ReadPaint(text, positions, pieces)) {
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
      [&](std::size_t /*triangle*/, const std::vector<PaintPiece>& pieces) {
        for (const PaintPiece& piece : pieces) {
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
      [&](std::size_t i, const std::vector<PaintPiece>& pieces) {
        std::map<std::size_t, double> areas;
        for (const PaintPiece& piece : pieces) {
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
