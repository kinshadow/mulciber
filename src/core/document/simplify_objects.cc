#include "core/document/simplify_objects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

#include "core/document/carried_surface.h"
#include "core/document/object_operation.h"
#include "core/document/paint_tree.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

const TriangleAttributes* AttributesOf(const Part& part) {
  return part.file_data && part.file_data->mesh == part.mesh ? part.file_data->attributes.get()
                                                             : nullptr;
}

// Finds where the color or the painting changes.
class ColorBorders {
 public:
  explicit ColorBorders(const Part& part) : mesh_(*part.mesh), is_border_(mesh_.vertices().size()) {
    if (part.surface) {
      Add(part.surface->painted, part.surface->paint_text);
      AddColors(part.surface->corners);
    }
    if (const TriangleAttributes* const attributes = AttributesOf(part)) {
      for (const TriangleAttribute& attribute : *attributes) {
        if (attribute.name.starts_with("paint_")) {
          Add(attribute.values, attribute.text);
        }
      }
    }
  }

  // The triangles that may change. Those with a corner where the color changes stay, so each of the
  // others is of one color with all around it. Empty if there are no borders.
  std::vector<std::uint32_t> Inside() const {
    std::vector<std::uint32_t> result;
    if (!has_borders_) {
      return result;
    }
    for (std::uint32_t i = 0; i < mesh_.triangles().size(); ++i) {
      const Triangle& t = mesh_.triangles()[i];
      if ((is_border_[t[0]] | is_border_[t[1]] | is_border_[t[2]]) == 0) {
        result.push_back(i);
      }
    }
    return result;
  }
  bool has_borders() const { return has_borders_; }

 private:
  void Mark(std::uint32_t vertex) {
    is_border_[vertex] = 1;
    has_borders_ = true;
  }

  void Add(std::span<const SurfaceColors::Painted> values, std::string_view text) {
    constexpr std::uint32_t kMixed = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> kinds(mesh_.triangles().size());  // 0 if it isn't painted.
    std::map<std::string_view, std::uint32_t> known;
    std::vector<PaintPiece> pieces;
    for (const SurfaceColors::Painted& value : values) {
      const std::string_view own = text.substr(value.start, value.length);
      auto [kind, is_new] = known.try_emplace(own, static_cast<std::uint32_t>(known.size() + 1));
      if (is_new) {
        pieces.clear();
        if (!ReadPaint(own, {{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}}, pieces) || pieces.size() > 1) {
          kind->second = kMixed;
        }
      }
      kinds[value.triangle] = kind->second;
    }
    constexpr std::uint32_t kUnknown = kMixed - 1;
    std::vector<std::uint32_t> at_vertex(mesh_.vertices().size(), kUnknown);
    for (std::size_t i = 0; i < kinds.size(); ++i) {
      for (const std::uint32_t corner : mesh_.triangles()[i]) {
        if (at_vertex[corner] == kUnknown) {
          at_vertex[corner] = kinds[i];
        }
        if (kinds[i] == kMixed || at_vertex[corner] != kinds[i]) {
          Mark(corner);
        }
      }
    }
  }

  void AddColors(std::span<const SurfaceColors::Corners> colors) {
    if (colors.empty()) {
      return;
    }
    std::vector<std::optional<Color>> at_vertex(mesh_.vertices().size());
    std::vector<std::uint8_t> is_known(mesh_.vertices().size());
    auto next = colors.begin();
    for (std::uint32_t i = 0; i < mesh_.triangles().size(); ++i) {
      const bool has_color = next != colors.end() && next->triangle == i;
      for (std::size_t k = 0; k < 3; ++k) {
        const std::uint32_t corner = mesh_.triangles()[i].at(k);
        const std::optional<Color> color =
            has_color ? std::optional(next->colors.at(k)) : std::nullopt;
        if (is_known[corner] == 0) {
          is_known[corner] = 1;
          at_vertex[corner] = color;
        } else if (at_vertex[corner] != color) {
          Mark(corner);
        }
      }
      if (has_color) {
        ++next;
      }
    }
  }

  const Mesh& mesh_;
  std::vector<std::uint8_t> is_border_;
  bool has_borders_ = false;
};

using Place = std::tuple<float, float, float>;

// Colors that change from corner to corner go with the corners, which are all old ones.
void TakeCornerColors(Part& part, const Part& before, std::span<const TriangleSource> sources) {
  if (!before.surface || before.surface->corners.empty() || !part.surface) {
    return;
  }
  // Only those of triangles that changed, which have no border of colors at any corner.
  std::map<Place, Color> colors;
  const auto place = [](const Mesh& mesh, std::uint32_t triangle, std::size_t corner) {
    const Vec3f& p = mesh.vertices()[mesh.triangles()[triangle].at(corner)];
    return Place(p.x, p.y, p.z);
  };
  SurfaceColors surface = *part.surface;
  for (const SurfaceColors::Corners& item : surface.corners) {
    if (sources[item.triangle].is_changed) {
      for (std::size_t k = 0; k < 3; ++k) {
        colors.try_emplace(place(*part.mesh, item.triangle, k));
      }
    }
  }
  for (const SurfaceColors::Corners& item : before.surface->corners) {
    for (std::size_t k = 0; k < 3; ++k) {
      const auto found = colors.find(place(*before.mesh, item.triangle, k));
      if (found != colors.end()) {
        found->second = item.colors.at(k);
      }
    }
  }
  for (SurfaceColors::Corners& item : surface.corners) {
    if (sources[item.triangle].is_changed) {
      for (std::size_t k = 0; k < 3; ++k) {
        item.colors.at(k) = colors[place(*part.mesh, item.triangle, k)];
      }
    }
  }
  part.surface = std::make_shared<const SurfaceColors>(std::move(surface));
  if (part.file_data) {
    PartFileData data = *part.file_data;
    data.surface = part.surface;
    part.file_data = std::make_shared<const PartFileData>(std::move(data));
  }
}

struct Simplified {
  MeshPtr mesh;  // Null if nothing changed.
  std::vector<TriangleSource> sources;
  double moved = 0;  // In the part.
  std::size_t kept_for_colors = 0;
};

std::variant<Simplified, ObjectChangeError> SimplifyPart(const MeshOperation& operation,
                                                         const Part& part, double most,
                                                         double target,
                                                         ObjectOperationContext& context) {
  const ColorBorders borders(part);
  MeshSelection selection;
  Simplified result;
  if (borders.has_borders()) {
    selection.triangles = borders.Inside();
    result.kept_for_colors = part.mesh->triangles().size() - selection.triangles.size();
    if (selection.triangles.empty()) {
      return result;
    }
  }
  auto run =
      operation.Run(*part.mesh, selection, {{"change_mm", most}, {"triangles", target}}, context);
  if (const auto* error = std::get_if<OperationError>(&run)) {
    return ErrorFor(*error);
  }
  auto& done = std::get<OperationResult>(run);
  result.mesh = std::move(done.mesh);
  result.sources = std::move(done.sources);
  result.moved = done.largest_move_mm;
  return result;
}

void Replace(Part& part, const Simplified& simplified, const std::function<bool()>& is_canceled) {
  const Part before = part;
  part.mesh = simplified.mesh;
  part.ForgetSettings();
  std::vector<SolidTriangle> origins;
  origins.reserve(simplified.sources.size());
  for (const TriangleSource& source : simplified.sources) {
    origins.push_back({0, source.triangle});
  }
  const std::array<SurfaceSource, 1> from = {
      SurfaceSource{.part = &before, .transform = {}, .filament = {}, .has_attributes = true}};
  CarrySurface(part, origins, from, FinestPaint(part.transform), is_canceled);
  TakeCornerColors(part, before, simplified.sources);
}

}  // namespace

std::vector<std::uint32_t> WithoutColorBorders(const Part& part,
                                               std::vector<std::uint32_t> triangles) {
  const ColorBorders borders(part);
  if (borders.has_borders()) {
    const std::vector<std::uint32_t> inside = borders.Inside();
    std::erase_if(triangles, [&inside](std::uint32_t triangle) {
      return !std::ranges::binary_search(inside, triangle);
    });
  }
  return triangles;
}

std::size_t CountTriangles(const Scene& scene, const std::vector<ObjectId>& objects) {
  std::size_t result = 0;
  for (const Object& object : scene.objects) {
    if (IsChosen(object, objects)) {
      for (const Part& part : object.parts) {
        result += part.mesh->triangles().size();
      }
    }
  }
  return result;
}

std::variant<SimplifiedObjects, ObjectChangeError> SimplifyObjects(const Scene& scene,
                                                                   const SimplifyRequest& request,
                                                                   SolidProgress& progress,
                                                                   MemoryBudget& memory) {
  const MeshOperation* const operation = FindOperation("simplify");
  if (operation == nullptr) {
    return ObjectChangeError::kNotInThisBuild;
  }
  try {
    SimplifiedObjects result;
    result.scene = scene;
    result.before = CountTriangles(scene, request.objects);
    const double share =
        request.triangles && result.before > 0
            ? static_cast<double>(*request.triangles) / static_cast<double>(result.before)
            : 0;
    std::size_t part_count = 0;
    for (const Object& object : scene.objects) {
      part_count += IsChosen(object, request.objects) ? object.parts.size() : 0;
    }
    // Objects that were duplicated share everything, and still do afterwards.
    using Key = std::tuple<MeshPtr, SurfaceColorsPtr, PartFileDataPtr, double>;
    std::map<Key, Simplified> known;
    std::size_t step = 0;
    const std::function<bool()> is_canceled = [&progress] { return progress.is_canceled(); };
    for (Object& object : result.scene.objects) {
      if (!IsChosen(object, request.objects)) {
        continue;
      }
      for (Part& part : object.parts) {
        progress.StartStep(step++, part_count);
        const double scale = LargestScale(object, part);
        const Key key(part.mesh, part.surface, part.file_data, scale);
        auto found = known.find(key);
        if (found == known.end()) {
          constexpr double kNoLimit = 1e6;
          const double most = request.most_mm && scale > 0 ? *request.most_mm / scale : kNoLimit;
          const double target =
              std::floor(share * static_cast<double>(part.mesh->triangles().size()));
          ObjectOperationContext context(memory, progress);
          auto simplified = SimplifyPart(*operation, part, most, target, context);
          if (const auto* error = std::get_if<ObjectChangeError>(&simplified)) {
            return *error;
          }
          found = known.emplace(key, std::get<Simplified>(std::move(simplified))).first;
        }
        const Simplified& simplified = found->second;
        result.kept_for_colors += simplified.kept_for_colors;
        if (simplified.mesh) {
          result.is_changed = true;
          result.change_mm = std::max(result.change_mm, simplified.moved * scale);
          Replace(part, simplified, is_canceled);
        }
        if (progress.is_canceled()) {
          return ObjectChangeError::kCanceled;
        }
        result.after += part.mesh->triangles().size();
      }
      KeepOnGround(scene, request.ground_mm, object);
    }
    return result;
  } catch (const std::bad_alloc&) {
    return ObjectChangeError::kOutOfMemory;
  } catch (const std::exception&) {
    return ObjectChangeError::kFailed;
  }
}

}  // namespace mulciber
