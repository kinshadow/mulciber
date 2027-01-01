// Reads and writes Wavefront OBJ files, and the colors in their MTL files.
#include <tiny_obj_loader.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <map>
#include <numeric>
#include <span>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "common/joined_positions.h"
#include "mulciber_plugin.hpp"
#include "obj/obj_export.h"
#include "obj/polygon.h"

namespace {

using mulciber_plugins::Position;
using mulciber_sdk::Job;
using mulciber_sdk::PluginError;

using Rgba = std::array<std::uint8_t, 4>;

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

const MulciberHost* host = nullptr;

// Gives the file to the library piece by piece, and reports progress.
class FileBuffer : public std::streambuf {
 public:
  explicit FileBuffer(const Job& job) : job_(job), data_(kPieceSize) {}

  bool has_lines_or_points() const { return has_lines_or_points_; }

 protected:
  int_type underflow() override {
    const std::size_t count = job_.Read(offset_, data_);
    if (count == 0) {
      return traits_type::eof();
    }
    offset_ += count;
    job_.ReportProgress(static_cast<double>(offset_) / static_cast<double>(job_.file_size()) * 0.8);
    // The library skips these without a word. It is enough to notice one of them.
    const std::string_view piece(data_.data(), count);
    has_lines_or_points_ = has_lines_or_points_ || piece.find("\nl ") != std::string_view::npos ||
                           piece.find("\np ") != std::string_view::npos;
    setg(data_.data(), data_.data(), data_.data() + count);
    return traits_type::to_int_type(data_.front());
  }

 private:
  static constexpr std::size_t kPieceSize = 1 << 20;

  const Job& job_;
  std::vector<char> data_;
  std::uint64_t offset_ = 0;
  bool has_lines_or_points_ = false;
};

std::uint8_t ToByte(float value) {
  return value > 0 ? static_cast<std::uint8_t>(std::lround(std::min(value, 1.0F) * 255)) : 0;
}

Rgba ToRgba(float red, float green, float blue) {
  return {ToByte(red), ToByte(green), ToByte(blue), 255};
}

// Triangles between a `g` line and the next.
struct Group {
  std::string name;
  std::vector<std::uint32_t> corners;    // Numbers of `v` lines.
  std::vector<std::uint32_t> materials;  // One for each triangle.
};

struct NamedObject {
  std::string name;
  std::vector<Group> groups;
};

// What the lines of the file say.
class Contents : public tinyobj::MaterialReader {
 public:
  explicit Contents(const Job& job) : job_(job) {}

  // Called by the library for each file of materials. It divides names at spaces, until this
  // returns true, so what was not found before may be the start of this name.
  bool operator()(const std::string& name, std::vector<tinyobj::material_t>* materials,
                  std::map<std::string, int>* numbers, std::string* warning,
                  std::string* error) override {
    std::string text;
    bool is_found = job_.ReadNeighbor(name, text);
    missing_file_ += (missing_file_.empty() ? "" : " ") + name;
    for (std::size_t start = 0; !is_found && start != std::string::npos;) {
      is_found = job_.ReadNeighbor(std::string_view(missing_file_).substr(start), text);
      start = missing_file_.find(' ', start);
      start = start == std::string::npos ? start : start + 1;
    }
    if (!is_found) {
      return false;
    }
    missing_file_.clear();
    std::istringstream stream(text);
    tinyobj::LoadMtl(numbers, materials, &stream, warning, error);
    colors_.clear();
    for (const tinyobj::material_t& material : *materials) {
      colors_.push_back(ToRgba(material.diffuse[0], material.diffuse[1], material.diffuse[2]));
    }
    return true;
  }

  void AddVertex(const Position& position, const Rgba* color) {
    if (!std::ranges::all_of(position, [](float value) { return std::isfinite(value); })) {
      throw PluginError(MULCIBER_DAMAGED, "It has a position that isn't a number.");
    }
    if (color != nullptr) {
      vertex_colors_.resize(vertices_.size());
      vertex_colors_.push_back(*color);
    }
    vertices_.push_back(positions_.NumberOf(position));
  }

  void AddFace(std::span<const tinyobj::index_t> indices) {
    face_.clear();
    face_positions_.clear();
    for (const tinyobj::index_t& index : indices) {
      const std::uint32_t vertex = VertexAt(index.vertex_index);
      face_.push_back(vertex);
      face_positions_.push_back(positions_.at(vertices_[vertex]));
    }
    Group& group = CurrentGroup();
    if (face_.size() == 3) {
      group.corners.insert(group.corners.end(), face_.begin(), face_.end());
      group.materials.push_back(material_);
      return;
    }
    for (const auto& triangle : mulciber_plugins::DividePolygon(face_positions_)) {
      for (const std::uint32_t corner : triangle) {
        group.corners.push_back(face_[corner]);
      }
      group.materials.push_back(material_);
    }
  }

  void StartObject(std::string name) {
    has_objects_ = true;
    objects_.push_back({std::move(name), {}});
    group_ = kNone;
  }

  void StartGroup(std::string name) {
    if (objects_.empty()) {
      objects_.emplace_back();
    }
    // Some programs go back to an earlier group.
    std::vector<Group>& groups = objects_.back().groups;
    const auto [place, is_new] = group_numbers_.try_emplace(
        {objects_.size(), name}, static_cast<std::uint32_t>(groups.size()));
    if (is_new) {
      groups.push_back({std::move(name), {}, {}});
    }
    group_ = place->second;
  }

  void UseMaterial(int number) {
    material_ = number >= 0 ? static_cast<std::uint32_t>(number) : kNone;
  }

  void Send(bool has_lines_or_points);

 private:
  // Counts from 1, or from -1 backward.
  std::uint32_t VertexAt(int index) const {
    const auto count = static_cast<std::int64_t>(vertices_.size());
    const std::int64_t number = index > 0 ? std::int64_t{index} - 1 : count + index;
    if (index == 0 || number < 0 || number >= count) {
      throw PluginError(MULCIBER_DAMAGED, "A face uses a vertex that isn't there.");
    }
    return static_cast<std::uint32_t>(number);
  }

  Group& CurrentGroup() {
    if (group_ == kNone) {
      StartGroup({});
    }
    return objects_.back().groups[group_];
  }

  void SendObject(const NamedObject& object, std::vector<std::uint32_t>& scratch);
  void SendPart(std::uint32_t object, std::string_view name, std::span<const Group* const> groups,
                std::vector<std::uint32_t>& scratch) const;
  // Its alpha is 0 if it has none.
  Rgba ColorOf(std::uint32_t vertex, std::uint32_t material) const;

  const Job& job_;
  mulciber_plugins::JoinedPositions positions_;
  std::vector<std::uint32_t> vertices_;  // The number in positions_ of each `v` line.
  std::vector<Rgba> vertex_colors_;  // For the first vertices. Those without have an alpha of 0.
  std::vector<Rgba> colors_;         // Of materials.
  std::string missing_file_;         // Or several.
  std::vector<NamedObject> objects_;
  std::map<std::pair<std::size_t, std::string>, std::uint32_t> group_numbers_;
  bool has_objects_ = false;
  std::uint32_t group_ = kNone;
  std::uint32_t material_ = kNone;
  std::vector<std::uint32_t> face_;
  std::vector<Position> face_positions_;
};

Rgba Contents::ColorOf(std::uint32_t vertex, std::uint32_t material) const {
  if (vertex < vertex_colors_.size() && vertex_colors_[vertex][3] > 0) {
    return vertex_colors_[vertex];
  }
  return material < colors_.size() ? colors_[material] : Rgba{};
}

// `scratch` has kNone for each position, before and after.
void Contents::SendPart(std::uint32_t object, std::string_view name,
                        std::span<const Group* const> groups,
                        std::vector<std::uint32_t>& scratch) const {
  std::vector<float> positions;
  std::vector<std::uint32_t> used;
  std::vector<std::uint32_t> triangles;
  std::vector<std::uint8_t> colors;
  bool is_one_color = true;
  for (const Group* group : groups) {
    for (std::size_t i = 0; i < group->corners.size(); ++i) {
      const std::uint32_t vertex = group->corners[i];
      const std::uint32_t position = vertices_[vertex];
      if (scratch[position] == kNone) {
        scratch[position] = static_cast<std::uint32_t>(used.size());
        used.push_back(position);
        const Position values = positions_.at(position);
        positions.insert(positions.end(), values.begin(), values.end());
      }
      triangles.push_back(scratch[position]);
      const Rgba color = ColorOf(vertex, group->materials[i / 3]);
      colors.insert(colors.end(), color.begin(), color.end());
      is_one_color = is_one_color && std::equal(color.begin(), color.end(), colors.begin());
    }
  }
  for (const std::uint32_t position : used) {
    scratch[position] = kNone;
  }
  const bool has_color = is_one_color && colors[3] > 0;
  job_.AddPart(object, {.name = name,
                        .positions = positions,
                        .triangles = triangles,
                        .color = has_color ? colors.data() : nullptr,
                        .corner_colors = is_one_color ? std::span<const std::uint8_t>() : colors});
}

// Groups often divide one closed surface, such as the sides of a box. Alone, each would have holes.
// So those that share a position become one part.
void Contents::SendObject(const NamedObject& object, std::vector<std::uint32_t>& scratch) {
  const std::vector<Group>& groups = object.groups;
  std::vector<std::uint32_t> parent(groups.size());
  std::iota(parent.begin(), parent.end(), 0U);
  const auto root = [&parent](std::uint32_t i) {
    while (parent[i] != i) {
      parent[i] = parent[parent[i]];
      i = parent[i];
    }
    return i;
  };
  for (std::uint32_t i = 0; i < groups.size(); ++i) {
    for (const std::uint32_t vertex : groups[i].corners) {
      std::uint32_t& owner = scratch[vertices_[vertex]];
      if (owner == kNone) {
        owner = i;
      } else if (owner != i) {
        const std::uint32_t a = root(owner);
        const std::uint32_t b = root(i);
        parent[std::max(a, b)] = std::min(a, b);
        owner = i;
      }
    }
  }
  for (const Group& group : groups) {
    for (const std::uint32_t vertex : group.corners) {
      scratch[vertices_[vertex]] = kNone;
    }
  }

  std::map<std::uint32_t, std::vector<const Group*>> parts;
  for (std::uint32_t i = 0; i < groups.size(); ++i) {
    if (!groups[i].corners.empty()) {
      parts[root(i)].push_back(&groups[i]);
    }
  }
  if (parts.empty()) {
    return;
  }
  // Without `o` lines, separate groups are objects.
  std::uint32_t number = has_objects_ ? job_.AddObject(object.name) : 0;
  for (const auto& [first, members] : parts) {
    // One name can't stand for all, and the name of the only thing is less helpful than the file's.
    const bool has_name = parts.size() > 1 || (has_objects_ && members.size() == 1);
    const std::string_view name = has_name ? std::string_view(groups[first].name) : "";
    if (!has_objects_) {
      number = job_.AddObject(name);
    }
    SendPart(number, name, members, scratch);
  }
}

void Contents::Send(bool has_lines_or_points) {
  if (!missing_file_.empty()) {
    job_.AddWarning("The colors are missing, since this file can't be read: " + missing_file_);
  }
  if (has_lines_or_points) {
    job_.AddWarning("Lines and points in the file were left out.");
  }
  std::vector<std::uint32_t> scratch(positions_.size(), kNone);
  for (const NamedObject& object : objects_) {
    SendObject(object, scratch);
  }
}

Contents& ContentsOf(void* data) { return *static_cast<Contents*>(data); }

void ImportObj(const Job& job) {
  FileBuffer buffer(job);
  std::istream stream(&buffer);
  // Otherwise a stream swallows exceptions, such as that for cancel.
  stream.exceptions(std::ios::badbit);
  Contents contents(job);

  tinyobj::callback_t callbacks;
  callbacks.vertex_color_cb = [](void* data, float x, float y, float z, float red, float green,
                                 float blue, bool has_color) {
    const Rgba color = ToRgba(red, green, blue);
    ContentsOf(data).AddVertex({x, y, z}, has_color ? &color : nullptr);
  };
  callbacks.index_cb = [](void* data, tinyobj::index_t* indices, int count) {
    ContentsOf(data).AddFace({indices, static_cast<std::size_t>(count)});
  };
  callbacks.usemtl_cb = [](void* data, const char* /*name*/, int number) {
    ContentsOf(data).UseMaterial(number);
  };
  callbacks.group_cb = [](void* data, const char** names, int count) {
    std::string name;
    for (int i = 0; i < count; ++i) {
      name += (i > 0 ? " " : "") + std::string(names[i]);
    }
    ContentsOf(data).StartGroup(std::move(name));
  };
  callbacks.object_cb = [](void* data, const char* name) { ContentsOf(data).StartObject(name); };
  std::string warnings;
  std::string errors;
  tinyobj::LoadObjWithCallback(stream, callbacks, &contents, &contents, &warnings, &errors);
  contents.Send(buffer.has_lines_or_points());
}

// OBJ has no mark of its own, so this looks for lines that such files have.
int32_t Probe(const MulciberProbe* probe) {
  const std::string_view head(reinterpret_cast<const char*>(probe->head), probe->head_length);
  const std::string_view extension(probe->extension.data,
                                   static_cast<std::size_t>(probe->extension.length));
  if (head.find('\0') != std::string_view::npos) {
    return 0;
  }
  const auto has_line = [head](std::string_view start) {
    return head.starts_with(start) ||
           head.find("\n" + std::string(start)) != std::string_view::npos;
  };
  const bool has_vertices = has_line("v ") || has_line("v\t");
  if (extension == "obj") {
    return has_vertices ? 95 : 30;
  }
  return has_vertices && has_line("f ") ? 60 : 0;
}

MulciberStatus ImportFile(MulciberJob* job) { return mulciber_sdk::Guard(*host, job, ImportObj); }

MulciberStatus ExportFile(MulciberJob* job, MulciberString /*extension*/) {
  return mulciber_sdk::Guard(*host, job, mulciber_plugins::ExportObj);
}

constexpr MulciberExporter kExporter{.struct_size = sizeof(MulciberExporter),
                                     .export_file = ExportFile};

constexpr MulciberImporter kImporter{
    .struct_size = sizeof(MulciberImporter), .probe = Probe, .import_file = ImportFile};

constexpr MulciberPlugin kPlugin{.struct_size = sizeof(MulciberPlugin),
                                 .interface_major = MULCIBER_INTERFACE_MAJOR,
                                 .interface_minor = MULCIBER_INTERFACE_MINOR,
                                 .importer = &kImporter,
                                 .exporter = &kExporter,
                                 .tools = nullptr};

}  // namespace

const MulciberPlugin* mulciber_plugin_init(const MulciberHost* plugin_host) {
  host = plugin_host;
  return &kPlugin;
}
