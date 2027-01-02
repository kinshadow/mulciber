// Writes glTF 2.0, as one file (.glb) or as text with its numbers beside it (.gltf and .bin). The
// assimp plugin reads both.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "common/colored_vertices.h"
#include "mulciber_plugin.hpp"

namespace {

using mulciber_plugins::ColoredVertices;
using mulciber_plugins::ColorVertices;
using mulciber_plugins::Rgba;
using mulciber_sdk::Job;
using mulciber_sdk::Part;
using mulciber_sdk::PluginError;
using nlohmann::json;

static_assert(std::endian::native == std::endian::little, "glTF files are little-endian");

// Numbers from the standard.
constexpr int kUnsignedShort = 5123;
constexpr int kUnsignedInt = 5125;
constexpr int kFloat = 5126;
constexpr int kVertices = 34962;
constexpr int kIndices = 34963;

const MulciberHost* host = nullptr;

// Colors in glTF are linear.
double ToLinear(std::uint8_t value) {
  const double color = value / 255.0;
  return color <= 0.04045 ? color / 12.92 : std::pow((color + 0.055) / 1.055, 2.4);
}

template <typename Item>
std::string_view BytesOf(const std::vector<Item>& items) {
  return {reinterpret_cast<const char*>(items.data()), items.size() * sizeof(Item)};
}

using LinearColor = std::array<std::uint16_t, 4>;

std::vector<LinearColor> LinearColors(const ColoredVertices& vertices) {
  std::vector<LinearColor> result;
  result.reserve(vertices.size());
  for (const Rgba& color : vertices.colors) {
    LinearColor linear = {0, 0, 0, 65535};
    for (std::size_t i = 0; i < 3; ++i) {
      linear[i] = static_cast<std::uint16_t>(std::lround(ToLinear(color[i]) * 65535));
    }
    result.push_back(linear);
  }
  return result;
}

class Exporter {
 public:
  explicit Exporter(const Job& job) : job_(job) {}

  void Run(bool is_one_file) {
    Describe();
    if (is_one_file) {
      WriteGlb();
    } else {
      gltf_["buffers"][0]["uri"] = EncodedName() + ".bin";
      job_.Write(gltf_.dump(1, ' ', false, json::error_handler_t::replace));
      WriteNumbers([this](std::string_view bytes) { job_.WriteCompanion("bin", bytes); });
    }
  }

 private:
  // Everything except the numbers, whose places are known from how many there are.
  void Describe() {
    gltf_ = {{"asset", {{"version", "2.0"}, {"generator", "Mulciber"}}},
             {"scene", 0},
             {"scenes", {{{"nodes", {0}}}}},
             {"accessors", json::array()},
             {"bufferViews", json::array()},
             {"meshes", json::array()},
             {"nodes", json::array()}};
    // From millimeters with z up to meters with y up, without changing any position.
    gltf_["nodes"].push_back(
        {{"name", "Mulciber"},
         {"matrix", {.001, 0, 0, 0, 0, 0, -.001, 0, 0, .001, 0, 0, 0, 0, 0, 1}},
         {"children", json::array()}});
    std::uint32_t object = 0;
    std::uint32_t last_object = std::numeric_limits<std::uint32_t>::max();
    for (std::uint32_t i = 0; i < job_.part_count(); ++i) {
      const Part part = job_.GetPart(i, object);
      if (object != last_object) {
        last_object = object;
        const std::string name(job_.ObjectName(object));
        gltf_["nodes"][0]["children"].push_back(gltf_["nodes"].size());
        gltf_["nodes"].push_back({{"name", name}, {"mesh", gltf_["meshes"].size()}});
        gltf_["meshes"].push_back({{"name", name}, {"primitives", json::array()}});
      }
      gltf_["meshes"].back()["primitives"].push_back(DescribePart(part));
    }
    gltf_["buffers"] = {{{"byteLength", size_}}};
  }

  json DescribePart(const Part& part) {
    const bool blends = !part.corner_colors.empty();
    const std::size_t vertex_count =
        blends ? ColorVertices(part).size() : part.positions.size() / 3;
    json attributes = {{"POSITION", AddList(vertex_count, 12, kFloat, "VEC3", kVertices)}};
    std::array<float, 3> lowest{};
    std::array<float, 3> highest{};
    lowest.fill(std::numeric_limits<float>::max());
    highest.fill(std::numeric_limits<float>::lowest());
    for (std::size_t i = 0; i < part.positions.size(); ++i) {
      lowest[i % 3] = std::min(lowest[i % 3], part.positions[i]);
      highest[i % 3] = std::max(highest[i % 3], part.positions[i]);
    }
    gltf_["accessors"].back()["min"] = lowest;
    gltf_["accessors"].back()["max"] = highest;
    if (blends) {
      attributes["COLOR_0"] = AddList(vertex_count, 8, kUnsignedShort, "VEC4", kVertices);
      gltf_["accessors"].back()["normalized"] = true;
    }
    json result = {
        {"attributes", attributes},
        {"indices", AddList(part.triangles.size(), 4, kUnsignedInt, "SCALAR", kIndices)}};
    if (blends) {
      result["material"] = AddMaterial({255, 255, 255, 255});
    } else if (part.color != nullptr) {
      result["material"] = AddMaterial({part.color[0], part.color[1], part.color[2], 255});
    }
    return result;
  }

  // Describes the next list of numbers, and returns the number of its description.
  std::size_t AddList(std::size_t count, std::size_t item_size, int type, const char* shape,
                      int target) {
    const std::uint64_t length = std::uint64_t{count} * item_size;
    gltf_["bufferViews"].push_back(
        {{"buffer", 0}, {"byteOffset", size_}, {"byteLength", length}, {"target", target}});
    gltf_["accessors"].push_back({{"bufferView", gltf_["bufferViews"].size() - 1},
                                  {"componentType", type},
                                  {"count", count},
                                  {"type", shape}});
    size_ += length;
    return gltf_["accessors"].size() - 1;
  }

  std::size_t AddMaterial(const Rgba& color) {
    const auto found = std::ranges::find(materials_, color);
    if (found == materials_.end()) {
      materials_.push_back(color);
      gltf_["materials"].push_back(
          {{"pbrMetallicRoughness",
            {{"baseColorFactor", {ToLinear(color[0]), ToLinear(color[1]), ToLinear(color[2]), 1}},
             {"metallicFactor", 0},
             {"roughnessFactor", 0.8}}}});
      return materials_.size() - 1;
    }
    return static_cast<std::size_t>(found - materials_.begin());
  }

  // In the order in which Describe() counted them.
  template <typename Write>
  void WriteNumbers(const Write& write) {
    std::uint32_t object = 0;
    for (std::uint32_t i = 0; i < job_.part_count(); ++i) {
      const Part part = job_.GetPart(i, object);
      const ColoredVertices vertices = ColorVertices(part);
      write(BytesOf(vertices.positions));
      if (!part.corner_colors.empty()) {
        write(BytesOf(LinearColors(vertices)));
      }
      write(BytesOf(vertices.triangles));
      job_.ReportProgress(static_cast<double>(i + 1) / job_.part_count());
    }
  }

  void WriteGlb() {
    constexpr std::size_t kAlignment = 4;
    std::string text = gltf_.dump(-1, ' ', false, json::error_handler_t::replace);
    text.resize((text.size() + kAlignment - 1) / kAlignment * kAlignment, ' ');
    const std::uint64_t total = 12 + 8 + text.size() + 8 + size_;
    if (total > std::numeric_limits<std::uint32_t>::max()) {
      throw PluginError(MULCIBER_UNSUPPORTED,
                        "A .glb file can't be larger than 4 GB. Export it as .gltf.");
    }
    constexpr std::uint32_t kMagic = 0x46546C67;
    constexpr std::uint32_t kJson = 0x4E4F534A;
    constexpr std::uint32_t kBinary = 0x004E4942;
    job_.Write(BytesOf(std::vector<std::uint32_t>{kMagic, 2, static_cast<std::uint32_t>(total),
                                                  static_cast<std::uint32_t>(text.size()), kJson}));
    job_.Write(text);
    job_.Write(BytesOf(std::vector<std::uint32_t>{static_cast<std::uint32_t>(size_), kBinary}));
    WriteNumbers([this](std::string_view bytes) { job_.Write(bytes); });
  }

  // The name of the file, as it has to be in an address.
  std::string EncodedName() const {
    constexpr std::string_view kDigits = "0123456789ABCDEF";
    std::string result;
    for (const char c : job_.file_name()) {
      const auto byte = static_cast<unsigned char>(c);
      const bool is_plain = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                            (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.';
      if (is_plain) {
        result += c;
      } else {
        result += {'%', kDigits[byte / 16U], kDigits[byte % 16U]};
      }
    }
    return result;
  }

  const Job& job_;
  json gltf_;
  std::uint64_t size_ = 0;  // Of all numbers so far, in bytes. Always divisible by 4.
  std::vector<Rgba> materials_;
};

MulciberStatus ExportFile(MulciberJob* plain_job, MulciberString extension) {
  return mulciber_sdk::Guard(*host, plain_job, [extension](const Job& job) {
    Exporter(job).Run(mulciber_sdk::ToView(extension) == "glb");
  });
}

constexpr MulciberExporter kExporter{.struct_size = sizeof(MulciberExporter),
                                     .export_file = ExportFile};

constexpr MulciberPlugin kPlugin{.struct_size = sizeof(MulciberPlugin),
                                 .interface_major = MULCIBER_INTERFACE_MAJOR,
                                 .interface_minor = MULCIBER_INTERFACE_MINOR,
                                 .importer = nullptr,
                                 .exporter = &kExporter,
                                 .tools = nullptr};

}  // namespace

const MulciberPlugin* mulciber_plugin_init(const MulciberHost* plugin_host) {
  host = plugin_host;
  return &kPlugin;
}
