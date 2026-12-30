#include "core/document/carried_surface.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/document/paint_tree.h"

namespace mulciber {
namespace {

using Corners = std::array<Vec3d, 3>;

Corners CornersOf(const Mesh& mesh, std::uint32_t triangle) {
  const Triangle& t = mesh.triangles()[triangle];
  return {ToDouble(mesh.vertices()[t[0]]), ToDouble(mesh.vertices()[t[1]]),
          ToDouble(mesh.vertices()[t[2]])};
}

// How much of each corner is in `point`, which lies on the triangle.
std::array<double, 3> SharesOf(const Vec3d& point, const Corners& corners) {
  const Vec3d normal = Cross(corners[1] - corners[0], corners[2] - corners[0]);
  const double size = Dot(normal, normal);
  if (size == 0) {
    return {1, 0, 0};
  }
  const double second = Dot(Cross(point - corners[0], corners[2] - corners[0]), normal) / size;
  const double third = Dot(Cross(corners[1] - corners[0], point - corners[0]), normal) / size;
  return {1 - second - third, second, third};
}

Color Mixed(const std::array<Color, 3>& colors, const std::array<double, 3>& shares) {
  const auto mix = [&](std::uint8_t Color::*channel) {
    double value = 0;
    for (std::size_t i = 0; i < 3; ++i) {
      value += shares.at(i) * colors.at(i).*channel;
    }
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 255.0)));
  };
  return {mix(&Color::red), mix(&Color::green), mix(&Color::blue), mix(&Color::alpha)};
}

// The corner of the old triangle that the new one starts at, if it is the same triangle.
std::optional<std::size_t> FirstCorner(const Corners& now, const Corners& old) {
  const double size = Length(old[1] - old[0]) + Length(old[2] - old[0]);
  const double most = 1e-6 * (size + Length(old[0]));
  for (std::size_t first = 0; first < 3; ++first) {
    if (Length(now[0] - old.at(first)) <= most &&
        Length(now[1] - old.at((first + 1) % 3)) <= most &&
        Length(now[2] - old.at((first + 2) % 3)) <= most) {
      return first;
    }
  }
  return std::nullopt;
}

// Where a new triangle was on the old mesh.
struct Placed {
  std::uint32_t old_triangle = 0;
  Corners corners;  // In the new mesh.
  Corners before;   // The same corners in the old mesh.
};

// Painting of one kind on an old mesh. Asked for its triangles in order.
class Layer {
 public:
  // What isn't painted gets the state `unpainted`.
  Layer(const Mesh& mesh, std::span<const SurfaceColors::Painted> values, std::string_view text,
        std::size_t unpainted)
      : mesh_(mesh), values_(values), text_(text), unpainted_(unpainted) {}

  // Empty if nothing is painted.
  std::string TextFor(const Placed& placed, double finest) {
    if (!is_read_ || placed.old_triangle != triangle_) {
      ReadTriangle(placed.old_triangle);
    }
    if (!is_readable_) {
      // It may mean something to others, as long as the triangle is the same.
      const auto first = FirstCorner(placed.before, CornersOf(mesh_, placed.old_triangle));
      return first == 0U ? std::string(tree_) : WholeOf(unpainted_);
    }
    if (pieces_.size() == 1) {
      return WholeOf(pieces_.front().state);
    }
    const Corners old = CornersOf(mesh_, placed.old_triangle);
    if (const auto first = FirstCorner(placed.before, old)) {
      return TurnedPaint(tree_, *first, unpainted_);
    }
    PaintTarget target{.places = {}, .corners = placed.corners};
    for (std::size_t i = 0; i < 3; ++i) {
      const std::array<double, 3> shares = SharesOf(placed.before.at(i), old);
      target.places.at(i) = {shares[1], shares[2], 0};
    }
    if (!copier_) {
      copier_.emplace(pieces_);
    }
    const std::string text = copier_->Copy(target, finest);
    return text == "0" ? std::string() : text;
  }

 private:
  static std::string WholeOf(std::size_t state) {
    return state == 0 ? std::string() : WholePaint(state);
  }

  void ReadTriangle(std::uint32_t triangle) {
    triangle_ = triangle;
    is_read_ = true;
    is_readable_ = true;
    copier_.reset();
    pieces_.clear();
    const auto found =
        std::ranges::lower_bound(values_, triangle, {}, &SurfaceColors::Painted::triangle);
    if (found != values_.end() && found->triangle == triangle) {
      tree_ = text_.substr(found->start, found->length);
      is_readable_ = ReadPaint(tree_, {{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}}, pieces_);
    }
    if (pieces_.empty()) {
      pieces_.push_back({});
    }
    for (PaintPiece& piece : pieces_) {
      piece.state = piece.state == 0 ? unpainted_ : piece.state;
    }
  }

  const Mesh& mesh_;
  std::span<const SurfaceColors::Painted> values_;
  std::string_view text_;
  std::size_t unpainted_;
  bool is_read_ = false;
  bool is_readable_ = false;
  std::uint32_t triangle_ = 0;
  std::string_view tree_;
  std::vector<PaintPiece> pieces_;
  std::optional<PaintCopier> copier_;
};

// Painting of the new mesh, in any order.
class NewLayer {
 public:
  void Add(std::uint32_t triangle, std::string text) {
    if (!text.empty()) {
      texts_.emplace_back(triangle, std::move(text));
    }
  }

  bool empty() const { return texts_.empty(); }

  void Finish(std::vector<SurfaceColors::Painted>& values, std::string& all_text) {
    std::ranges::sort(texts_, {}, &std::pair<std::uint32_t, std::string>::first);
    values.reserve(texts_.size());
    for (const auto& [triangle, text] : texts_) {
      values.push_back({triangle, static_cast<std::uint32_t>(text.size()), all_text.size()});
      all_text += text;
    }
  }

 private:
  std::vector<std::pair<std::uint32_t, std::string>> texts_;
};

const PartFileData* DataFor(const Part& part) {
  return part.file_data && part.file_data->mesh == part.mesh ? part.file_data.get() : nullptr;
}

// Everything that the triangles of one source bring along.
class Carrier {
 public:
  Carrier(const Part& result, const SurfaceSource& source)
      : result_(result), source_(source), to_old_(source.transform.Inverse().value_or(Matrix4())) {
    if (source.part == nullptr) {
      if (source.filament && source.filament != result.filament) {
        whole_ = WholePaint(*source.filament + 1);
      }
      return;
    }
    const Part& part = *source.part;
    if (part.filament && part.filament != result.filament) {
      unpainted_ = *part.filament + 1;
      whole_ = WholePaint(unpainted_);
    } else if (!part.filament && part.color && (result.filament || result.color != part.color)) {
      color_ = part.color;
    }
    if (part.surface && !part.surface->painted.empty()) {
      colors_.emplace(*part.mesh, part.surface->painted, part.surface->paint_text, unpainted_);
    }
    const PartFileData* const data = source.has_attributes ? DataFor(part) : nullptr;
    if (data != nullptr && data->attributes) {
      for (const TriangleAttribute& attribute : *data->attributes) {
        // Others may not be trees.
        if (attribute.name.starts_with("paint_")) {
          attributes_.emplace_back(attribute.name,
                                   Layer(*part.mesh, attribute.values, attribute.text, 0));
        }
      }
    }
  }

  bool BringsNothing() const {
    return whole_.empty() && !color_ && !colors_ && attributes_.empty() && !HasCorners();
  }

  // With `keeps_corners`, it is the same triangle, wherever it is now.
  void Carry(std::uint32_t triangle, std::uint32_t old_triangle, bool keeps_corners, double finest,
             NewLayer& painted, std::vector<SurfaceColors::Corners>& corners,
             std::map<std::string, NewLayer>& attributes) {
    if (color_) {
      corners.push_back({triangle, {*color_, *color_, *color_}});
    }
    if (!colors_ && !HasCorners() && attributes_.empty()) {
      painted.Add(triangle, whole_);
      return;
    }
    Placed placed{old_triangle, CornersOf(*result_.mesh, triangle), {}};
    if (keeps_corners && source_.part != nullptr) {
      placed.before = CornersOf(*source_.part->mesh, old_triangle);
    } else {
      for (std::size_t i = 0; i < 3; ++i) {
        placed.before.at(i) = to_old_.TransformPoint(placed.corners.at(i));
      }
    }
    if (HasCorners()) {
      CarryCorners(triangle, placed, corners);
    }
    painted.Add(triangle, colors_ ? colors_->TextFor(placed, finest) : whole_);
    for (auto& [name, layer] : attributes_) {
      attributes[name].Add(triangle, layer.TextFor(placed, finest));
    }
  }

 private:
  bool HasCorners() const {
    return source_.part != nullptr && source_.part->surface &&
           !source_.part->surface->corners.empty();
  }

  void CarryCorners(std::uint32_t triangle, const Placed& placed,
                    std::vector<SurfaceColors::Corners>& corners) const {
    const std::vector<SurfaceColors::Corners>& all = source_.part->surface->corners;
    const auto found =
        std::ranges::lower_bound(all, placed.old_triangle, {}, &SurfaceColors::Corners::triangle);
    if (found == all.end() || found->triangle != placed.old_triangle) {
      return;
    }
    const Corners old = CornersOf(*source_.part->mesh, placed.old_triangle);
    SurfaceColors::Corners item{triangle, {}};
    for (std::size_t i = 0; i < 3; ++i) {
      item.colors.at(i) = Mixed(found->colors, SharesOf(placed.before.at(i), old));
    }
    if (color_) {
      corners.pop_back();  // This one comes first.
    }
    corners.push_back(item);
  }

  const Part& result_;
  const SurfaceSource& source_;
  Matrix4 to_old_;
  std::size_t unpainted_ = 0;
  std::string whole_;  // For triangles without painting of their own.
  std::optional<Color> color_;
  std::optional<Layer> colors_;
  std::vector<std::pair<std::string, Layer>> attributes_;
};

}  // namespace

void CarrySurface(Part& result, std::span<const SolidTriangle> origins,
                  std::span<const SurfaceSource> sources, double finest,
                  const std::function<bool()>& is_canceled,
                  std::span<const std::uint8_t> keeps_corners) {
  std::vector<Carrier> carriers;
  carriers.reserve(sources.size());
  for (const SurfaceSource& source : sources) {
    carriers.emplace_back(result, source);
  }
  // In the order of the old triangles, so that each is read only once.
  std::vector<std::uint32_t> order;
  for (std::uint32_t i = 0; i < origins.size(); ++i) {
    if (origins[i].mesh < carriers.size() && !carriers[origins[i].mesh].BringsNothing()) {
      order.push_back(i);
    }
  }
  std::ranges::sort(order, [&](std::uint32_t a, std::uint32_t b) {
    return std::tie(origins[a].mesh, origins[a].triangle, a) <
           std::tie(origins[b].mesh, origins[b].triangle, b);
  });

  SurfaceColors colors;
  NewLayer painted;
  std::map<std::string, NewLayer> layers;
  constexpr std::size_t kStepsBetweenChecks = 1024;
  for (std::size_t i = 0; i < order.size(); ++i) {
    if (i % kStepsBetweenChecks == 0 && is_canceled && is_canceled()) {
      return;
    }
    const SolidTriangle& origin = origins[order[i]];
    const bool keeps = !keeps_corners.empty() && keeps_corners[order[i]] != 0;
    carriers[origin.mesh].Carry(order[i], origin.triangle, keeps, finest, painted, colors.corners,
                                layers);
  }
  std::ranges::sort(colors.corners, {}, &SurfaceColors::Corners::triangle);
  painted.Finish(colors.painted, colors.paint_text);

  auto attributes = std::make_shared<TriangleAttributes>();
  for (auto& [name, layer] : layers) {
    if (!layer.empty()) {
      TriangleAttribute& attribute = attributes->emplace_back(TriangleAttribute{name, {}, {}});
      layer.Finish(attribute.values, attribute.text);
    }
  }
  result.surface =
      colors.empty() ? nullptr : std::make_shared<const SurfaceColors>(std::move(colors));
  if (result.file_data || !attributes->empty()) {
    PartFileData data{.mesh = result.mesh,
                      .surface = result.surface,
                      .attributes = nullptr,
                      .settings = result.file_data ? result.file_data->settings : std::string(),
                      .is_piece = true};
    if (!attributes->empty()) {
      data.attributes = std::move(attributes);
    }
    result.file_data = std::make_shared<const PartFileData>(std::move(data));
  }
}

double FinestPaint(const Matrix4& to_world) {
  constexpr double kFinestMm = 0.1;
  const Vec3d x = to_world.TransformVector({1, 0, 0});
  const Vec3d y = to_world.TransformVector({0, 1, 0});
  const Vec3d z = to_world.TransformVector({0, 0, 1});
  const double scale = std::cbrt(std::abs(Dot(x, Cross(y, z))));
  return scale > 0 ? kFinestMm / scale : kFinestMm;
}

}  // namespace mulciber
