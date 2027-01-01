// Makes solids from the shapes of SVG files: a flat one for each color, side by side.
#include <manifold/manifold.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <pugixml.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mulciber_plugin.hpp"
#include "svg/drawing.h"

namespace {

using manifold::CrossSection;
using mulciber_sdk::Job;
using mulciber_sdk::PluginError;
using mulciber_svg::Color;
using mulciber_svg::Drawing;
using mulciber_svg::Shape;

const MulciberHost* host = nullptr;

constexpr double kThicknessMm = 3;

// Shapes that follow each other with the same color become one.
std::vector<Shape> Joined(std::vector<Shape> shapes) {
  std::vector<Shape> result;
  for (std::size_t start = 0; start < shapes.size();) {
    std::vector<CrossSection> areas;
    std::size_t end = start;
    for (; end < shapes.size() && shapes[end].color == shapes[start].color; ++end) {
      areas.push_back(std::move(shapes[end].area));
    }
    result.push_back(
        {CrossSection::BatchBoolean(areas, manifold::OpType::Add), shapes[start].color});
    start = end;
  }
  return result;
}

// What can be seen of each color where nothing else covers it.
using Layers = std::map<Color, CrossSection>;

CrossSection AllOf(const Layers& layers) {
  std::vector<CrossSection> areas;
  areas.reserve(layers.size());
  for (const auto& [color, area] : layers) {
    areas.push_back(area);
  }
  return CrossSection::BatchBoolean(areas, manifold::OpType::Add);
}

// Puts halves together, and those from their halves. One shape after the other would take far
// longer for thousands of them.
Layers Seen(std::span<const Shape> shapes, const std::function<void()>& on_step) {
  on_step();
  if (shapes.empty()) {
    return {};
  }
  if (shapes.size() == 1) {
    return {{shapes[0].color, shapes[0].area}};
  }
  const std::size_t half = shapes.size() / 2;
  Layers result = Seen(shapes.first(half), on_step);
  const Layers above = Seen(shapes.subspan(half), on_step);
  const CrossSection cover = AllOf(above);
  for (auto& [color, area] : result) {
    area -= cover;
  }
  for (const auto& [color, area] : above) {
    result[color] += area;
  }
  return result;
}

std::string NameOf(Color color) {
  constexpr std::string_view kDigits = "0123456789ABCDEF";
  std::string name = "#";
  for (int shift = 20; shift >= 0; shift -= 4) {
    name += kDigits[color >> static_cast<unsigned>(shift) & 0xFU];
  }
  return name;
}

struct Solid {
  Color color = 0;
  std::vector<float> positions = {};
  std::vector<std::uint32_t> triangles = {};
};

Solid Raised(const CrossSection& area, Color color) {
  // Away with corners that lie so close that they become one as 32-bit numbers.
  constexpr double kFinestMm = 0.0005;
  Solid solid{.color = color};
  const manifold::Polygons loops = area.Simplify(kFinestMm).ToPolygons();
  if (loops.empty()) {
    return solid;
  }
  const manifold::Manifold raised = manifold::Manifold::Extrude(loops, kThicknessMm);
  if (raised.Status() != manifold::Manifold::Error::NoError) {
    throw PluginError(MULCIBER_FAILED, "A shape can't be made solid.");
  }
  const manifold::MeshGL mesh = raised.GetMeshGL();
  solid.positions.reserve(mesh.NumVert() * std::size_t{3});
  for (std::size_t i = 0; i < mesh.vertProperties.size(); i += mesh.numProp) {
    solid.positions.insert(solid.positions.end(), &mesh.vertProperties[i],
                           &mesh.vertProperties[i] + 3);
  }
  solid.triangles.assign(mesh.triVerts.begin(), mesh.triVerts.end());
  return solid;
}

std::string List(const std::vector<std::string>& things) {
  std::string result;
  for (const std::string& thing : things) {
    result += (result.empty() ? "" : ", ") + thing;
  }
  return result;
}

void ImportSvg(const Job& job) {
  constexpr std::uint64_t kLargestFile = 256 << 20;
  if (job.file_size() > kLargestFile) {
    throw PluginError(MULCIBER_UNSUPPORTED, "It is too large for a drawing.");
  }
  std::string data(static_cast<std::size_t>(job.file_size()), '\0');
  if (job.Read(0, data) < data.size()) {
    throw PluginError(MULCIBER_CANNOT_READ);
  }
  pugi::xml_document document;
  if (!document.load_buffer_inplace(data.data(), data.size())) {
    throw PluginError(MULCIBER_DAMAGED);
  }
  const Drawing drawing = mulciber_svg::ReadDrawing(document, [&job] { job.ReportProgress(0.1); });
  const std::vector<Shape> shapes = Joined(drawing.shapes);
  double steps = 0;
  Layers layers = Seen(shapes, [&] {
    job.ReportProgress(0.2 + 0.6 * steps++ / (2 * static_cast<double>(shapes.size())));
  });
  std::vector<Solid> solids;
  for (const Shape& shape : shapes) {
    // In the order in which the colors appear.
    const auto layer = layers.find(shape.color);
    if (layer != layers.end()) {
      if (Solid solid = Raised(layer->second, shape.color); !solid.triangles.empty()) {
        solids.push_back(std::move(solid));
      }
      layers.erase(layer);
    }
  }
  if (solids.empty() && !drawing.left_out.empty()) {
    throw PluginError(MULCIBER_UNSUPPORTED,
                      "It has no shapes that can be made solid, only: " + List(drawing.left_out) +
                          ". A drawing program can turn text into paths.");
  }
  if (drawing.has_unit) {
    job.SetUnit(1);
  }
  if (solids.empty()) {
    return;
  }
  const std::uint32_t object = job.AddObject({});
  for (const Solid& solid : solids) {
    // A drawing with one color, mostly black, can be printed in any.
    const std::array<std::uint8_t, 4> color = {static_cast<std::uint8_t>(solid.color >> 16U),
                                               static_cast<std::uint8_t>(solid.color >> 8U & 0xFFU),
                                               static_cast<std::uint8_t>(solid.color & 0xFFU), 255};
    const std::string name = solids.size() > 1 ? NameOf(solid.color) : std::string();
    job.AddPart(object, {.name = name,
                         .positions = solid.positions,
                         .triangles = solid.triangles,
                         .color = solids.size() > 1 ? color.data() : nullptr});
  }
  if (!drawing.left_out.empty()) {
    job.AddWarning("Not everything in the drawing could be used: " + List(drawing.left_out) + ".");
  }
}

int32_t Probe(const MulciberProbe* probe) {
  const std::string_view head(reinterpret_cast<const char*>(probe->head), probe->head_length);
  const std::string_view extension(probe->extension.data,
                                   static_cast<std::size_t>(probe->extension.length));
  if (head.find("<svg") != std::string_view::npos ||
      head.find("<svg:svg") != std::string_view::npos) {
    return 90;
  }
  return extension == "svg" ? 30 : 0;
}

MulciberStatus ImportFile(MulciberJob* job) { return mulciber_sdk::Guard(*host, job, ImportSvg); }

constexpr MulciberImporter kImporter{
    .struct_size = sizeof(MulciberImporter), .probe = Probe, .import_file = ImportFile};

constexpr MulciberPlugin kPlugin{.struct_size = sizeof(MulciberPlugin),
                                 .interface_major = MULCIBER_INTERFACE_MAJOR,
                                 .interface_minor = MULCIBER_INTERFACE_MINOR,
                                 .importer = &kImporter,
                                 .exporter = nullptr,
                                 .tools = nullptr};

}  // namespace

const MulciberPlugin* mulciber_plugin_init(const MulciberHost* plugin_host) {
  host = plugin_host;
  return &kPlugin;
}
