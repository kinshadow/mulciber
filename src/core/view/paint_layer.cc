#include "core/view/paint_layer.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace mulciber {
namespace {

constexpr std::array<std::pair<PaintLayer, std::string_view>, 3> kAttributes = {
    {{PaintLayer::kSupports, "paint_supports"},
     {PaintLayer::kSeam, "paint_seam"},
     {PaintLayer::kFuzzySkin, "paint_fuzzy_skin"}}};

const TriangleAttribute* Find(const Part& part, std::string_view name) {
  // What was in the file may be about another mesh.
  if (!part.file_data || !part.file_data->attributes || part.file_data->mesh != part.mesh) {
    return nullptr;
  }
  for (const TriangleAttribute& attribute : *part.file_data->attributes) {
    if (attribute.name == name && !attribute.values.empty()) {
      return &attribute;
    }
  }
  return nullptr;
}

}  // namespace

SurfaceColorsPtr LayerOf(const Part& part, PaintLayer layer) {
  for (const auto& [known, name] : kAttributes) {
    if (known != layer) {
      continue;
    }
    if (const TriangleAttribute* const attribute = Find(part, name)) {
      SurfaceColors result;
      result.painted = attribute->values;
      result.paint_text = attribute->text;
      return std::make_shared<const SurfaceColors>(std::move(result));
    }
  }
  return nullptr;
}

std::set<PaintLayer> LayersOf(const Scene& scene) {
  std::set<PaintLayer> result = {PaintLayer::kColors};
  for (const Object& object : scene.objects) {
    for (const Part& part : object.parts) {
      for (const auto& [layer, name] : kAttributes) {
        if (!result.contains(layer) && Find(part, name) != nullptr) {
          result.insert(layer);
        }
      }
    }
  }
  return result;
}

}  // namespace mulciber
