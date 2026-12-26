#include "core/io/project_writer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <locale>
#include <new>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

#include "core/io/model_text.h"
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

// Writes the 3D model part. Object numbers count from 1, in the order of writing.
class ModelWriter {
 public:
  ModelWriter() { out_.imbue(std::locale::classic()); }

  // What Write() came across.
  const PrimitiveRecords& primitives() const { return primitives_; }

  std::string Write(const Scene& scene, std::string_view version) {
    out_ << R"(<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">
 <metadata name="Application">)"
         << kApplication << version << "</metadata>\n <resources>\n";
    std::vector<std::uint32_t> numbers;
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
  std::uint32_t WriteObject(const Object& object) {
    const Part& first = object.parts.front();
    if (object.parts.size() == 1 && first.name == object.name && first.transform == Matrix4()) {
      return WriteMesh(object.name, first);
    }
    std::vector<std::uint32_t> numbers;
    numbers.reserve(object.parts.size());
    for (const Part& part : object.parts) {
      numbers.push_back(WriteMesh(part.name, part));
    }
    const std::uint32_t number = StartObject(object.name);
    out_ << "   <components>\n";
    for (std::size_t i = 0; i < numbers.size(); ++i) {
      out_ << "    <component objectid=\"" << numbers[i] << '"';
      WriteTransform(object.parts[i].transform);
      out_ << "/>\n";
    }
    out_ << "   </components>\n  </object>\n";
    return number;
  }

  std::uint32_t StartObject(const std::string& name) {
    out_ << "  <object id=\"" << next_number_ << R"(" type="model" name=")" << EscapedXml(name)
         << "\">\n";
    return next_number_++;
  }

  std::uint32_t WriteMesh(const std::string& name, const Part& part) {
    MeshObject object;
    object.color_group = HasOwnColors(part) ? next_number_++ : 0;
    object.id = next_number_++;
    object.attributes = " name=\"" + EscapedXml(name) + "\"";
    if (part.primitive) {
      primitives_[object.id] = {HashOf(*part.mesh), *part.primitive};
    }
    WriteMeshObject(out_, object, part);
    return object.id;
  }

  void WriteTransform(const Matrix4& transform) {
    if (transform != Matrix4()) {
      out_ << " transform=\"" << TransformText(transform) << '"';
    }
  }

  std::ostringstream out_;
  PrimitiveRecords primitives_;
  std::uint32_t next_number_ = 1;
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

Scene ForPlainFile(const Scene& scene) {
  Scene result = scene;
  const auto is_normal = [](const Part& part) { return part.role == PartRole::kNormal; };
  for (Object& object : result.objects) {
    if (std::ranges::any_of(object.parts, is_normal)) {
      std::erase_if(object.parts, [&](const Part& part) { return !is_normal(part); });
    }
    for (Part& part : object.parts) {
      part.color = scene.PartColor(part);
      part.filament.reset();
    }
  }
  return result;
}

std::optional<SaveError> WriteProject(const Scene& scene, const std::filesystem::path& destination,
                                      std::string_view version) {
  return WithoutThrowing([&]() -> std::optional<SaveError> {
    ModelWriter writer;
    std::string model = writer.Write(ForPlainFile(scene), version);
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
