#include "core/io/project_writer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <locale>
#include <new>
#include <span>
#include <sstream>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>

#include "core/io/package.h"
#include "core/io/primitive_records.h"
#include "core/io/replacement_file.h"

namespace mulciber {
namespace {

constexpr std::string_view kApplication = "Mulciber-";

constexpr const char* kContentTypesName = "[Content_Types].xml";
constexpr const char* kContentTypes =
    R"(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
 <Default Extension="json" ContentType="application/json"/>
 <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
 <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
</Types>
)";

constexpr const char* kRelationshipsName = "_rels/.rels";
constexpr const char* kRelationshipsStart =
    R"(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
 <Relationship Target="/3D/3dmodel.model" Id="rel-1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
)";

constexpr const char* kModelName = "3D/3dmodel.model";

// For the value of an attribute.
std::string Escaped(std::string_view text) {
  std::string result;
  for (const char c : text) {
    switch (c) {
      case '&':
        result += "&amp;";
        break;
      case '<':
        result += "&lt;";
        break;
      case '"':
        result += "&quot;";
        break;
      default:
        // XML has no way to write the other control characters.
        result += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
    }
  }
  return result;
}

bool HasColors(const Scene& scene) {
  return std::ranges::any_of(scene.objects, [](const Object& object) {
    return std::ranges::any_of(object.parts, [](const Part& part) {
      return part.color || (part.surface && !part.surface->corners.empty());
    });
  });
}

// Such as "#FF8000FF".
std::string ToText(const Color& color) {
  constexpr std::string_view kDigits = "0123456789ABCDEF";
  std::string result = "#";
  for (const unsigned value : {color.red, color.green, color.blue, color.alpha}) {
    result += kDigits[value / 16];
    result += kDigits[value % 16];
  }
  return result;
}

// The colors of a part, each once, as a group in the 3MF Materials extension.
class ColorGroup {
 public:
  explicit ColorGroup(const Part& part) {
    if (part.color) {
      Add(*part.color);  // The first, since the part refers to it.
    }
    if (part.surface) {
      for (const SurfaceColors::Corners& corners : part.surface->corners) {
        std::ranges::for_each(corners.colors, [this](const Color& color) { Add(color); });
      }
    }
  }

  const std::vector<Color>& colors() const { return colors_; }
  std::size_t IndexOf(const Color& color) const { return numbers_.at(KeyOf(color)); }

 private:
  static std::uint32_t KeyOf(const Color& color) {
    return std::uint32_t{color.red} << 24U | std::uint32_t{color.green} << 16U |
           std::uint32_t{color.blue} << 8U | color.alpha;
  }

  void Add(const Color& color) {
    if (numbers_.try_emplace(KeyOf(color), colors_.size()).second) {
      colors_.push_back(color);
    }
  }

  std::vector<Color> colors_;
  std::unordered_map<std::uint32_t, std::size_t> numbers_;
};

// Writes the 3D model part. Object numbers count from 1, in the order of writing.
class ModelWriter {
 public:
  ModelWriter() {
    out_.imbue(std::locale::classic());
    // Enough to read back the same number. Vertices need only 9 digits.
    out_.precision(17);
  }

  // What Write() came across.
  const PrimitiveRecords& primitives() const { return primitives_; }

  std::string Write(const Scene& scene, std::string_view version) {
    out_ << R"(<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02")"
         << (HasColors(scene)
                 ? R"( xmlns:m="http://schemas.microsoft.com/3dmanufacturing/material/2015/02")"
                 : "")
         << ">\n <metadata name=\"Application\">" << kApplication << version
         << "</metadata>\n <resources>\n";
    std::vector<int> numbers;
    numbers.reserve(scene.objects.size());
    for (const Object& object : scene.objects) {
      numbers.push_back(WriteObject(object));
    }
    out_ << " </resources>\n <build>\n";
    for (std::size_t i = 0; i < scene.objects.size(); ++i) {
      for (const Instance& instance : scene.objects[i].instances) {
        out_ << "  <item objectid=\"" << numbers[i] << '"';
        WriteTransform(scene.WorldTransform(instance));
        out_ << "/>\n";
      }
    }
    out_ << " </build>\n</model>\n";
    return std::move(out_).str();
  }

 private:
  // Returns the object's number.
  int WriteObject(const Object& object) {
    const Part& first = object.parts.front();
    if (object.parts.size() == 1 && first.name == object.name && first.transform == Matrix4()) {
      return WriteMesh(object.name, first);
    }
    std::vector<int> numbers;
    numbers.reserve(object.parts.size());
    for (const Part& part : object.parts) {
      numbers.push_back(WriteMesh(part.name, part));
    }
    const int number = StartObject(object.name);
    out_ << "   <components>\n";
    for (std::size_t i = 0; i < numbers.size(); ++i) {
      out_ << "    <component objectid=\"" << numbers[i] << '"';
      WriteTransform(object.parts[i].transform);
      out_ << "/>\n";
    }
    out_ << "   </components>\n  </object>\n";
    return number;
  }

  // `color_group` is its number, or 0 if the object has no color of its own.
  int StartObject(const std::string& name, int color_group = 0) {
    out_ << "  <object id=\"" << next_number_ << R"(" type="model" name=")" << Escaped(name) << '"';
    if (color_group > 0) {
      out_ << " pid=\"" << color_group << R"(" pindex="0")";
    }
    out_ << ">\n";
    return next_number_++;
  }

  // Returns its number, or 0 if there are no colors.
  int WriteColors(const ColorGroup& group) {
    if (group.colors().empty()) {
      return 0;
    }
    out_ << "  <m:colorgroup id=\"" << next_number_ << "\">\n";
    for (const Color& color : group.colors()) {
      out_ << "   <m:color color=\"" << ToText(color) << "\"/>\n";
    }
    out_ << "  </m:colorgroup>\n";
    return next_number_++;
  }

  int WriteMesh(const std::string& name, const Part& part) {
    const Mesh& mesh = *part.mesh;
    const ColorGroup colors(part);
    const int color_group = WriteColors(colors);
    const int number = StartObject(name, part.color ? color_group : 0);
    if (part.primitive) {
      primitives_[static_cast<std::uint32_t>(number)] = {HashOf(mesh), *part.primitive};
    }
    out_ << "   <mesh>\n    <vertices>\n";
    const std::streamsize precision = out_.precision(9);
    for (const Vec3f& vertex : mesh.vertices()) {
      out_ << "     <vertex x=\"" << vertex.x << "\" y=\"" << vertex.y << "\" z=\"" << vertex.z
           << "\"/>\n";
    }
    out_.precision(precision);
    out_ << "    </vertices>\n    <triangles>\n";
    std::span<const SurfaceColors::Corners> colored;
    if (part.surface) {
      colored = part.surface->corners;
    }
    for (std::size_t i = 0; i < mesh.triangles().size(); ++i) {
      const Triangle& triangle = mesh.triangles()[i];
      out_ << "     <triangle v1=\"" << triangle[0] << "\" v2=\"" << triangle[1] << "\" v3=\""
           << triangle[2] << '"';
      if (!colored.empty() && colored.front().triangle == i) {
        const auto& [first, second, third] = colored.front().colors;
        out_ << " pid=\"" << color_group << "\" p1=\"" << colors.IndexOf(first) << "\" p2=\""
             << colors.IndexOf(second) << "\" p3=\"" << colors.IndexOf(third) << '"';
        colored = colored.subspan(1);
      }
      out_ << "/>\n";
    }
    out_ << "    </triangles>\n   </mesh>\n  </object>\n";
    return number;
  }

  void WriteTransform(const Matrix4& transform) {
    if (transform == Matrix4()) {
      return;
    }
    // See ParseTransform() for the order.
    const char* separator = " transform=\"";
    for (std::size_t column = 0; column < 4; ++column) {
      for (std::size_t row = 0; row < 3; ++row) {
        out_ << separator << transform.at(row, column);
        separator = " ";
      }
    }
    out_ << '"';
  }

  std::ostringstream out_;
  PrimitiveRecords primitives_;
  int next_number_ = 1;
};

// Runs `save`, which returns an optional SaveError, and turns exceptions into one.
template <typename Save>
std::optional<SaveError> WithoutThrowing(Save save) {
  try {
    return save();
  } catch (const std::bad_alloc&) {
    return SaveError::kOutOfMemory;
  } catch (const std::exception&) {
    return SaveError::kCannotWrite;
  }
}

}  // namespace

std::optional<FileStamp> FileStamp::Of(const std::filesystem::path& path) {
  std::error_code size_error;
  std::error_code time_error;
  const FileStamp stamp{std::filesystem::file_size(path, size_error),
                        std::filesystem::last_write_time(path, time_error)};
  return size_error || time_error ? std::nullopt : std::optional(stamp);
}

bool CanWriteEverything(const Scene& scene) {
  return scene.plates.size() == 1 && scene.plates.front().name.empty() &&
         std::ranges::all_of(scene.objects, [](const Object& object) {
           return std::ranges::all_of(object.parts, [](const Part& part) {
             return part.role == PartRole::kNormal && !part.filament &&
                    (!part.surface || part.surface->painted.empty());
           });
         });
}

std::optional<SaveError> WriteProject(const Scene& scene, const std::filesystem::path& destination,
                                      std::string_view version) {
  return WithoutThrowing([&]() -> std::optional<SaveError> {
    ModelWriter writer;
    std::string model = writer.Write(scene, version);
    std::string relationships = kRelationshipsStart;
    Package::NewParts parts = {{kContentTypesName, kContentTypes}};
    if (!writer.primitives().empty()) {
      relationships += " <Relationship Target=\"/" + std::string(kOwnDataName) +
                       "\" Id=\"rel-2\" Type=\"" + std::string(kOwnDataRelationship) + "\"/>\n";
      parts.emplace_back(kOwnDataName, ToJson(writer.primitives()));
    }
    parts.emplace_back(kRelationshipsName, relationships + "</Relationships>\n");
    parts.emplace_back(kModelName, std::move(model));
    return Package::Create(destination, parts) ? std::optional(SaveError::kCannotWrite)
                                               : std::nullopt;
  });
}

std::optional<SaveError> CopyProject(const std::filesystem::path& original, const FileStamp& stamp,
                                     const std::filesystem::path& destination) {
  return WithoutThrowing([&]() -> std::optional<SaveError> {
    if (FileStamp::Of(original) != stamp) {
      return SaveError::kOriginalChanged;
    }
    ReplacementFile file(destination);
    std::filesystem::copy_file(original, file.path());
    // The original may be protected from writing. The copy is the user's own.
    std::filesystem::permissions(file.path(), std::filesystem::perms::owner_write,
                                 std::filesystem::perm_options::add);
    // Another program may have changed it while it was copied.
    if (FileStamp::Of(original) != stamp) {
      return SaveError::kOriginalChanged;
    }
    return std::filesystem::file_size(file.path()) == stamp.size && file.Commit()
               ? std::nullopt
               : std::optional(SaveError::kCannotWrite);
  });
}

bool IsOwnProject(std::string_view application, const std::vector<std::string>& part_names) {
  return application.starts_with(kApplication) &&
         std::ranges::all_of(part_names, [](const std::string& name) {
           return name == kContentTypesName || name == kRelationshipsName || name == kModelName ||
                  name == kOwnDataName;
         });
}

}  // namespace mulciber
