#include "obj/obj_export.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mulciber_plugins {
namespace {

using mulciber_sdk::Job;
using mulciber_sdk::Part;

using Rgba = std::array<std::uint8_t, 4>;

constexpr std::string_view kNoMaterial = "none";

// Enough digits to read back the same number. The worker never changes the language of numbers.
void AppendNumber(std::string& text, float value) {
  std::array<char, 32> digits{};
  const int length = std::snprintf(digits.data(), digits.size(), " %.9g", double{value});
  text.append(digits.data(), static_cast<std::size_t>(length));
}

void AppendColor(std::string& text, const Rgba& color) {
  for (std::size_t i = 0; i < 3; ++i) {
    std::array<char, 32> digits{};
    const int length =
        std::snprintf(digits.data(), digits.size(), " %.4f", static_cast<double>(color[i]) / 255);
    text.append(digits.data(), static_cast<std::size_t>(length));
  }
}

// Of a name in one line.
std::string OneLine(std::string_view name) {
  std::string result(name);
  std::ranges::replace_if(result, [](char c) { return static_cast<unsigned char>(c) < 0x20; }, ' ');
  return result;
}

class Exporter {
 public:
  explicit Exporter(const Job& job) : job_(job) {}

  void Run() {
    std::uint64_t triangle_count = 0;
    std::uint32_t object = 0;
    for (std::uint32_t i = 0; i < job_.part_count(); ++i) {
      const Part part = job_.GetPart(i, object);
      triangle_count += part.triangles.size() / 3;
      CollectMaterials(part);
    }
    total_ = static_cast<double>(std::max<std::uint64_t>(triangle_count, 1));

    text_ = "# Wavefront OBJ from Mulciber, in millimeters\n";
    if (!materials_.empty()) {
      text_ += "mtllib " + std::string(job_.file_name()) + ".mtl\n";
      WriteMaterials();
    }
    std::optional<std::uint32_t> current;
    std::set<std::string> names;
    for (std::uint32_t i = 0; i < job_.part_count(); ++i) {
      const Part part = job_.GetPart(i, object);
      if (current != object) {
        current = object;
        names.clear();
        text_ += "o " + OneLine(job_.ObjectName(object)) + "\n";
      }
      // Two groups with the same name are one group.
      const std::string name = OneLine(part.name.empty() ? job_.ObjectName(object) : part.name);
      std::string unique = name;
      for (int number = 2; !names.insert(unique).second; ++number) {
        unique = name + " " + std::to_string(number);
      }
      text_ += "g " + unique + "\n";
      WritePart(part);
    }
    job_.Write(text_);
  }

 private:
  // More are not materials any more, but a picture.
  static constexpr std::size_t kMaxMaterials = 1000;

  static Rgba CornerColor(const Part& part, std::size_t corner) {
    Rgba color{};
    std::ranges::copy(part.corner_colors.subspan(corner * 4, 4), color.begin());
    return color;
  }

  // The color of the whole triangle, with an alpha of 0 if it has none.
  static Rgba TriangleColor(const Part& part, std::size_t triangle) {
    Rgba color{};
    if (!part.corner_colors.empty()) {
      color = CornerColor(part, triangle * 3);
    }
    if (color[3] == 0 && part.color != nullptr) {
      std::copy_n(part.color, color.size(), color.begin());
    }
    return color;
  }

  void CollectMaterials(const Part& part) {
    std::set<Rgba> colors;
    const std::size_t count = part.corner_colors.empty() ? 1 : part.triangles.size() / 3;
    bool blends = false;
    for (std::size_t i = 0; i < count && !blends; ++i) {
      if (!part.corner_colors.empty()) {
        const Rgba first = CornerColor(part, i * 3);
        blends = first != CornerColor(part, i * 3 + 1) || first != CornerColor(part, i * 3 + 2);
      }
      if (const Rgba color = TriangleColor(part, i); color[3] > 0) {
        colors.insert(color);
      }
      blends = blends || colors.size() > kMaxMaterials;
    }
    uses_materials_.push_back(!blends);
    if (blends) {
      return;
    }
    for (const Rgba& color : colors) {
      std::array<char, 16> name{};
      std::snprintf(name.data(), name.size(), "color_%02x%02x%02x", unsigned{color[0]},
                    unsigned{color[1]}, unsigned{color[2]});
      materials_.try_emplace(color, name.data());
    }
  }

  void WriteMaterials() {
    std::string text =
        "# Colors from Mulciber\nnewmtl " + std::string(kNoMaterial) + "\nKd 0.8 0.8 0.8\n";
    std::set<std::string> written;
    for (const auto& [color, name] : materials_) {
      // Colors that differ only in how clear they are have the same name.
      if (written.insert(name).second) {
        text += "newmtl " + name + "\nKd";
        AppendColor(text, color);
        text += '\n';
      }
    }
    job_.WriteCompanion("mtl", text);
  }

  void WritePart(const Part& part) {
    const bool uses_materials = uses_materials_[part_number_++];
    uses_materials ? WriteWithMaterials(part) : WriteWithVertexColors(part);
  }

  void WriteWithMaterials(const Part& part) {
    for (std::size_t i = 0; i < part.positions.size(); i += 3) {
      WriteVertex(part.positions.subspan(i, 3), nullptr);
    }
    std::string_view material;
    for (std::size_t i = 0; i < part.triangles.size() / 3; ++i) {
      const auto found = materials_.find(TriangleColor(part, i));
      const std::string_view next =
          found != materials_.end() ? std::string_view(found->second) : kNoMaterial;
      if (!materials_.empty() && next != material) {
        material = next;
        text_ += "usemtl " + std::string(material) + "\n";
      }
      const auto triangle = part.triangles.subspan(i * 3, 3);
      WriteFace(first_vertex_ + triangle[0], first_vertex_ + triangle[1],
                first_vertex_ + triangle[2]);
    }
    first_vertex_ += part.positions.size() / 3;
  }

  // Vertices are repeated where colors meet.
  void WriteWithVertexColors(const Part& part) {
    std::map<std::pair<std::uint32_t, Rgba>, std::uint64_t> numbers;
    std::vector<std::uint64_t> corners;
    corners.reserve(part.triangles.size());
    for (std::size_t i = 0; i < part.triangles.size(); ++i) {
      Rgba color = CornerColor(part, i);
      if (color[3] == 0) {
        color = TriangleColor(part, i / 3);
      }
      const std::uint32_t vertex = part.triangles[i];
      const auto [place, is_new] =
          numbers.try_emplace({vertex, color}, first_vertex_ + numbers.size());
      if (is_new) {
        WriteVertex(part.positions.subspan(std::size_t{vertex} * 3, 3),
                    color[3] > 0 ? &color : nullptr);
      }
      corners.push_back(place->second);
    }
    if (!materials_.empty()) {
      text_ += "usemtl " + std::string(kNoMaterial) + "\n";
    }
    for (std::size_t i = 0; i < corners.size(); i += 3) {
      WriteFace(corners[i], corners[i + 1], corners[i + 2]);
    }
    first_vertex_ += numbers.size();
  }

  void WriteVertex(std::span<const float> position, const Rgba* color) {
    text_ += 'v';
    for (const float value : position) {
      AppendNumber(text_, value);
    }
    if (color != nullptr) {
      AppendColor(text_, *color);
    }
    text_ += '\n';
    WriteIfLong();
  }

  void WriteFace(std::uint64_t a, std::uint64_t b, std::uint64_t c) {
    text_ += "f " + std::to_string(a) + ' ' + std::to_string(b) + ' ' + std::to_string(c) + '\n';
    ++triangles_done_;
    WriteIfLong();
  }

  void WriteIfLong() {
    constexpr std::size_t kPieceSize = 1 << 20;
    if (text_.size() >= kPieceSize) {
      job_.Write(text_);
      text_.clear();
      job_.ReportProgress(static_cast<double>(triangles_done_) / total_);
    }
  }

  const Job& job_;
  std::string text_;
  std::map<Rgba, std::string> materials_;
  std::vector<bool> uses_materials_;  // For each part.
  std::size_t part_number_ = 0;
  std::uint64_t first_vertex_ = 1;  // Of the current part. OBJ counts from 1.
  std::uint64_t triangles_done_ = 0;
  double total_ = 1;
};

}  // namespace

void ExportObj(const Job& job) { Exporter(job).Run(); }

}  // namespace mulciber_plugins
