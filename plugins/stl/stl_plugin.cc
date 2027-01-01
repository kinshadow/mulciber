// Reads binary and text STL files, and writes binary ones.
#include <fast_float/fast_float.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "common/joined_positions.h"
#include "mulciber_plugin.hpp"

namespace {

using mulciber_sdk::Job;
using mulciber_sdk::PluginError;

using mulciber_plugins::Position;

const MulciberHost* host = nullptr;

constexpr std::size_t kHeaderSize = 84;  // 80 bytes of anything, and the number of triangles.
constexpr std::size_t kFacetSize = 50;   // A normal, three corners, and 2 bytes of anything.

std::uint32_t ReadCount(const char* bytes) {
  std::uint32_t result = 0;
  for (int i = 3; i >= 0; --i) {
    result = result << 8U | static_cast<unsigned char>(bytes[i]);
  }
  return result;
}

float ReadFloat(const char* bytes) { return std::bit_cast<float>(ReadCount(bytes)); }

// STL lists each corner of each triangle.
class Joiner {
 public:
  void Add(const Position& position) {
    if (!std::ranges::all_of(position, [](float value) { return std::isfinite(value); })) {
      throw PluginError(MULCIBER_DAMAGED, "It has a position that isn't a number.");
    }
    corners_.push_back(positions_.NumberOf(position));
  }

  std::span<const float> positions() const { return positions_.values(); }
  std::span<const std::uint32_t> corners() const { return corners_; }

 private:
  mulciber_plugins::JoinedPositions positions_;
  std::vector<std::uint32_t> corners_;
};

void AddMesh(const Job& job, std::string_view name, const Joiner& mesh) {
  if (mesh.corners().empty()) {
    return;
  }
  job.AddPart(job.AddObject(name),
              {.name = {}, .positions = mesh.positions(), .triangles = mesh.corners()});
}

void ImportBinary(const Job& job) {
  constexpr std::size_t kFacetsAtOnce = 20'000;
  std::array<char, kHeaderSize> header{};
  if (job.Read(0, header) < header.size()) {
    throw PluginError(MULCIBER_DAMAGED, "It is too short.");
  }
  const std::uint64_t declared = ReadCount(&header[80]);
  const std::uint64_t present = (job.file_size() - kHeaderSize) / kFacetSize;
  const std::uint64_t count = std::min(declared, present);
  if (present < declared) {
    job.AddWarning("The file ends too early, so some triangles are missing.");
  }

  Joiner mesh;
  std::vector<char> buffer(kFacetsAtOnce * kFacetSize);
  for (std::uint64_t done = 0; done < count;) {
    const auto facets =
        static_cast<std::size_t>(std::min<std::uint64_t>(count - done, kFacetsAtOnce));
    const std::span bytes = std::span(buffer).first(facets * kFacetSize);
    if (job.Read(kHeaderSize + done * kFacetSize, bytes) < bytes.size()) {
      throw PluginError(MULCIBER_CANNOT_READ);
    }
    for (std::size_t i = 0; i < facets; ++i) {
      const char* corner = &bytes[i * kFacetSize + 12];
      for (int j = 0; j < 3; ++j, corner += 12) {
        mesh.Add({ReadFloat(corner), ReadFloat(corner + 4), ReadFloat(corner + 8)});
      }
    }
    done += facets;
    job.ReportProgress(static_cast<double>(done) / static_cast<double>(count) * 0.9);
  }
  AddMesh(job, {}, mesh);
}

bool IsSpace(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

// Reads a file piece by piece.
class Text {
 public:
  explicit Text(const Job& job) : job_(job) {}

  // The next word, or an empty one at the end. Valid until the next call.
  std::string_view Word() {
    while (true) {
      while (start_ < data_.size() && IsSpace(data_[start_])) {
        ++start_;
      }
      std::size_t end = start_;
      while (end < data_.size() && !IsSpace(data_[end])) {
        ++end;
      }
      // A word at the end of the data may go on.
      if (end == data_.size() && ReadMore()) {
        continue;
      }
      const std::string_view word = std::string_view(data_).substr(start_, end - start_);
      start_ = end;
      return word;
    }
  }

  // What is left of this line, without spaces around it.
  std::string Line() {
    std::size_t end = data_.find_first_of("\r\n", start_);
    while (end == std::string::npos && ReadMore()) {
      end = data_.find_first_of("\r\n", start_);
    }
    end = std::min(end, data_.size());
    std::string_view line = std::string_view(data_).substr(start_, end - start_);
    start_ = end;
    while (!line.empty() && IsSpace(line.front())) {
      line.remove_prefix(1);
    }
    while (!line.empty() && IsSpace(line.back())) {
      line.remove_suffix(1);
    }
    return std::string(line);
  }

 private:
  // Drops what was used. False at the end of the file.
  bool ReadMore() {
    constexpr std::size_t kStep = 1 << 20;
    // No word or line of a real file is as long.
    constexpr std::size_t kMaxLength = 1 << 16;
    data_.erase(0, start_);
    start_ = 0;
    if (data_.size() > kMaxLength) {
      throw PluginError(MULCIBER_DAMAGED);
    }
    const std::size_t old_size = data_.size();
    data_.resize(old_size + kStep);
    const std::size_t count = job_.Read(offset_, std::span(data_).subspan(old_size));
    data_.resize(old_size + count);
    offset_ += count;
    job_.ReportProgress(static_cast<double>(offset_) /
                        static_cast<double>(std::max<std::uint64_t>(job_.file_size(), 1)) * 0.9);
    return count > 0;
  }

  const Job& job_;
  std::uint64_t offset_ = 0;
  std::string data_;
  std::size_t start_ = 0;
};

char ToLower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool IsWord(std::string_view text, std::string_view lower_case) {
  return std::ranges::equal(text, lower_case, {}, ToLower);
}

float ParseNumber(std::string_view word) {
  if (word.starts_with('+')) {
    word.remove_prefix(1);
  }
  float value = 0;
  const auto [end, error] = fast_float::from_chars(word.data(), word.data() + word.size(), value);
  if (error != std::errc() || end != word.data() + word.size()) {
    throw PluginError(MULCIBER_DAMAGED, "It has a position that isn't a number.");
  }
  return value;
}

void ImportText(const Job& job) {
  struct Solid {
    std::string name;
    Joiner mesh;
  };
  Text text(job);
  std::vector<Solid> solids;
  for (std::string_view word = text.Word(); !word.empty(); word = text.Word()) {
    if (IsWord(word, "solid")) {
      solids.push_back({text.Line(), {}});
    } else if (IsWord(word, "endsolid")) {
      text.Line();
    } else if (IsWord(word, "vertex")) {
      if (solids.empty()) {
        solids.emplace_back();
      }
      Position position{};
      for (float& value : position) {
        value = ParseNumber(text.Word());
      }
      solids.back().mesh.Add(position);
    } else if (IsWord(word, "endfacet") &&
               (solids.empty() || solids.back().mesh.corners().size() % 3 != 0)) {
      throw PluginError(MULCIBER_DAMAGED, "It has a face that isn't a triangle.");
    }
  }
  std::erase_if(solids, [](const Solid& solid) { return solid.mesh.corners().empty(); });
  if (!solids.empty() && solids.back().mesh.corners().size() % 3 != 0) {
    throw PluginError(MULCIBER_DAMAGED, "It ends in the middle of a triangle.");
  }
  for (const Solid& solid : solids) {
    // The name of a single one says less than that of the file. It is often that of the program.
    AddMesh(job, solids.size() > 1 ? std::string_view(solid.name) : std::string_view(), solid.mesh);
  }
}

bool HasExactSize(std::string_view head, std::uint64_t file_size) {
  return head.size() >= kHeaderSize &&
         file_size == kHeaderSize + std::uint64_t{ReadCount(&head[80])} * kFacetSize;
}

// Many binary files start with "solid" too.
bool IsText(std::string_view head) {
  const std::size_t start = head.find_first_not_of(" \t\r\n");
  if (start == std::string_view::npos || !IsWord(head.substr(start, 5), "solid")) {
    return false;
  }
  return head.find('\0') == std::string_view::npos;
}

int32_t Probe(const MulciberProbe* probe) {
  const std::string_view head(reinterpret_cast<const char*>(probe->head), probe->head_length);
  const std::string_view extension(probe->extension.data,
                                   static_cast<std::size_t>(probe->extension.length));
  if (HasExactSize(head, probe->file_size)) {
    return 100;
  }
  if (IsText(head)) {
    std::string lower(head);
    std::ranges::transform(lower, lower.begin(), ToLower);
    return lower.find("facet") != std::string::npos ? 95 : 40;
  }
  return extension == "stl" ? 30 : 0;
}

MulciberStatus ImportFile(MulciberJob* plain_job) {
  return mulciber_sdk::Guard(*host, plain_job, [](const Job& job) {
    constexpr std::size_t kHeadLength = 4096;
    std::string head(kHeadLength, '\0');
    head.resize(job.Read(0, head));
    if (IsText(head) && !HasExactSize(head, job.file_size())) {
      ImportText(job);
    } else {
      ImportBinary(job);
    }
  });
}

void AppendCount(std::string& bytes, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    bytes.push_back(static_cast<char>(value >> (8 * i) & 0xFFU));
  }
}

using Corners = std::array<Position, 3>;

// Zero for a triangle without an area, as is usual.
Position NormalOf(const Corners& corners) {
  std::array<std::array<double, 3>, 2> sides{};
  for (std::size_t i = 0; i < 2; ++i) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
      sides[i][axis] = double{corners[i + 1][axis]} - corners[0][axis];
    }
  }
  const auto& [a, b] = sides;
  const std::array<double, 3> cross = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                                       a[0] * b[1] - a[1] * b[0]};
  const double length = std::hypot(cross[0], cross[1], cross[2]);
  Position result{};
  for (std::size_t axis = 0; length > 0 && axis < 3; ++axis) {
    result[axis] = static_cast<float>(cross[axis] / length);
  }
  return result;
}

void ExportStl(const Job& job) {
  std::uint64_t count = 0;
  bool has_colors = false;
  std::uint32_t object = 0;
  for (std::uint32_t i = 0; i < job.part_count(); ++i) {
    const mulciber_sdk::Part part = job.GetPart(i, object);
    count += part.triangles.size() / 3;
    has_colors = has_colors || part.color != nullptr || !part.corner_colors.empty();
  }
  if (count > std::numeric_limits<std::uint32_t>::max()) {
    throw PluginError(MULCIBER_UNSUPPORTED, "STL files can't have so many triangles.");
  }
  // Must not begin with "solid", or some programs take it for text.
  std::string bytes = "Binary STL from Mulciber, in millimeters";
  bytes.resize(kHeaderSize - 4, ' ');
  AppendCount(bytes, static_cast<std::uint32_t>(count));

  constexpr std::size_t kPieceSize = 1 << 20;
  std::uint64_t done = 0;
  for (std::uint32_t i = 0; i < job.part_count(); ++i) {
    const mulciber_sdk::Part part = job.GetPart(i, object);
    for (std::size_t first = 0; first < part.triangles.size(); first += 3) {
      Corners corners{};
      for (std::size_t j = 0; j < 3; ++j) {
        const std::size_t vertex = std::size_t{part.triangles[first + j]} * 3;
        std::ranges::copy(part.positions.subspan(vertex, 3), corners[j].begin());
      }
      for (const Position& position : {NormalOf(corners), corners[0], corners[1], corners[2]}) {
        for (const float value : position) {
          AppendCount(bytes, std::bit_cast<std::uint32_t>(value));
        }
      }
      bytes.append(2, '\0');
      ++done;
      if (bytes.size() >= kPieceSize) {
        job.Write(bytes);
        bytes.clear();
        job.ReportProgress(static_cast<double>(done) / static_cast<double>(count));
      }
    }
  }
  job.Write(bytes);
  if (has_colors) {
    job.AddWarning("STL files can't hold colors.");
  }
  if (job.object_count() > 1) {
    job.AddWarning("STL files can't tell objects apart, so all of them are one object there.");
  }
}

MulciberStatus ExportFile(MulciberJob* job, MulciberString /*extension*/) {
  return mulciber_sdk::Guard(*host, job, ExportStl);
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
