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
  SurfaceBuilder(const Mesh& mesh, const SmoothNormals* normals)
      : mesh_(mesh), normals_(normals), first_(mesh.vertices().size(), kNone) {
    result_.vertices.reserve(mesh.vertices().size());
    next_.reserve(mesh.vertices().size());
    result_.triangles.reserve(mesh.triangles().size());
  }

  void Add(std::size_t triangle, const std::array<Color, 3>& colors) {
    const Triangle& vertices = mesh_.triangles()[triangle];
    const std::array<PackedNormal, 3> normals = NormalsOf(triangle);
    result_.triangles.push_back({Shared(vertices[0], colors[0], normals[0]),
                                 Shared(vertices[1], colors[1], normals[1]),
                                 Shared(vertices[2], colors[2], normals[2])});
  }

  // A piece of a triangle.
  void Add(std::size_t triangle, const Corners& corners, const Color& color) {
    const auto index = static_cast<std::uint32_t>(result_.vertices.size());
    for (const Vec3f& corner : corners) {
      result_.vertices.push_back({corner, color, NormalAt(triangle, corner)});
      next_.push_back(kNone);
    }
    result_.triangles.push_back({index, index + 1, index + 2});
  }

  ColoredSurface Finish() { return std::move(result_); }

 private:
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

  std::array<PackedNormal, 3> NormalsOf(std::size_t triangle) const {
    return normals_ != nullptr ? (*normals_)[triangle] : std::array<PackedNormal, 3>();
  }

  PackedNormal NormalAt(std::size_t triangle, const Vec3f& point) const {
    if (normals_ == nullptr) {
      return {};
    }
    const Triangle& vertices = mesh_.triangles()[triangle];
    const Vec3d place = ToDouble(point);
    const Vec3d a = ToDouble(mesh_.vertices()[vertices[0]]) - place;
    const Vec3d b = ToDouble(mesh_.vertices()[vertices[1]]) - place;
    const Vec3d c = ToDouble(mesh_.vertices()[vertices[2]]) - place;
    // The nearer a corner, the larger the area between the point and the other two.
    return MixedNormal((*normals_)[triangle],
                       {Length(Cross(b, c)), Length(Cross(c, a)), Length(Cross(a, b))});
  }

  // The vertex of the mesh in this color. Vertices are only repeated where colors or directions
  // meet.
  std::uint32_t Shared(std::uint32_t vertex, const Color& color, const PackedNormal& normal) {
    std::uint32_t* link = &first_[vertex];
    while (*link != kNone) {
      if (result_.vertices[*link].color == color && result_.vertices[*link].normal == normal) {
        return *link;
      }
      link = &next_[*link];
    }
    const auto index = static_cast<std::uint32_t>(result_.vertices.size());
    *link = index;
    result_.vertices.push_back({mesh_.vertices()[vertex], color, normal});
    next_.push_back(kNone);
    return index;
  }

  const Mesh& mesh_;
  const SmoothNormals* normals_;  // May be null.
  ColoredSurface result_;
  std::vector<std::uint32_t> first_;  // For each vertex of the mesh, one of its copies.
  std::vector<std::uint32_t> next_;   // For each copy, another of the same vertex.
};

const Color& ColorOf(const PaintPiece& piece, std::span<const Color> filaments, const Color& base) {
  return piece.state > 0 && piece.state <= filaments.size() ? filaments[piece.state - 1] : base;
}

// Calls `add_triangle` with the number of a triangle and the colors of its corners, or
// `add_pieces` with the number, the pieces if painting divides it, and the color of what isn't
// painted.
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
          add_pieces(i, pieces, MeanOf(triangle_colors));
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
                                  std::span<const Color> filaments, const Color& base,
                                  const SmoothNormals* normals) {
  SurfaceBuilder builder(mesh, normals);
  ForEachTriangle(
      mesh, colors, base, filaments,
      [&](std::size_t i, const std::array<Color, 3>& triangle_colors) {
        builder.Add(i, triangle_colors);
      },
      [&](std::size_t i, const std::vector<PaintPiece>& pieces, const Color& rest) {
        for (const PaintPiece& piece : pieces) {
          builder.Add(i, piece.corners, ColorOf(piece, filaments, rest));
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
      [&](std::size_t i, const std::vector<PaintPiece>& pieces, const Color& rest) {
        std::map<std::size_t, double> areas;
        for (const PaintPiece& piece : pieces) {
          areas[piece.state] += AreaOf(piece.corners);
        }
        const auto largest =
            std::ranges::max_element(areas, {}, [](const auto& entry) { return entry.second; });
        result.triangles[i].fill(ColorOf({{}, largest->first}, filaments, rest));
        result.is_approximate = result.is_approximate || areas.size() > 1;
      });
  return result;
}

}  // namespace mulciber
