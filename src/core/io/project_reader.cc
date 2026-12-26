#include "core/io/project_reader.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <new>
#include <nlohmann/json.hpp>
#include <optional>
#include <pugixml.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/io/model_parser.h"
#include "core/io/package.h"
#include "core/io/primitive_records.h"

namespace mulciber {
namespace {

using Kind = LoadError::Kind;

constexpr std::string_view kModelSettings = "Metadata/model_settings.config";
constexpr std::string_view kProjectSettings = "Metadata/project_settings.config";
constexpr std::string_view kBambuApplication = "BambuStudio-";

// The newest version that sample projects were read from, as major and minor.
constexpr std::pair kNewestTestedVersion = {2, 7};

// Components can refer to objects with more components, which multiplies quickly.
constexpr int kMaxDepth = 32;
constexpr std::size_t kMaxParts = 100'000;
constexpr std::size_t kMaxPlates = 1'000;

// Thrown and caught only in this file, since the error can arise deep in a recursion.
class LoadFailure : public std::exception {
 public:
  explicit LoadFailure(Kind kind, std::string detail = {}) : error_{kind, std::move(detail)} {}
  const char* what() const noexcept override { return "loading failed"; }
  const LoadError& error() const { return error_; }

 private:
  LoadError error_;
};

template <typename Number>
std::optional<Number> ToNumber(std::string_view text) {
  Number value{};
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc() && end == text.data() + text.size() ? std::optional(value)
                                                                  : std::nullopt;
}

// What Metadata/model_settings.config says. Numbers of filaments and plates count from 1 there, and
// from 0 here.
struct BambuSettings {
  struct Part {
    std::string name;
    PartRole role = PartRole::kNormal;
    std::optional<std::size_t> filament;
  };
  struct Object {
    std::string name;
    std::optional<std::size_t> filament;
    std::map<std::uint32_t, Part> parts;
  };

  std::map<std::uint32_t, Object> objects;
  std::vector<Plate> plates;
  // The plate of each copy, by object and number of the copy.
  std::map<std::pair<std::uint32_t, std::size_t>, std::size_t> plate_of_copy;
};

// The value of <metadata key="..." value="..."/> in `node`.
std::string_view Setting(const pugi::xml_node& node, const char* key) {
  return node.find_child_by_attribute("metadata", "key", key).attribute("value").as_string();
}

std::optional<std::size_t> FilamentSetting(const pugi::xml_node& node) {
  // 0 means that the slicer decides.
  const auto number = ToNumber<std::size_t>(Setting(node, "extruder"));
  return number && *number > 0 ? std::optional(*number - 1) : std::nullopt;
}

PartRole RoleFor(std::string_view subtype) {
  static const std::map<std::string_view, PartRole> roles = {
      {"negative_part", PartRole::kNegative},
      {"modifier_part", PartRole::kModifier},
      {"support_blocker", PartRole::kSupportBlocker},
      {"support_enforcer", PartRole::kSupportEnforcer}};
  const auto found = roles.find(subtype);
  return found != roles.end() ? found->second : PartRole::kNormal;
}

BambuSettings ParseModelSettings(const std::string& text) {
  BambuSettings result;
  pugi::xml_document document;
  if (!document.load_buffer(text.data(), text.size())) {
    throw LoadFailure(Kind::kDamaged, std::string(kModelSettings));
  }
  const pugi::xml_node config = document.child("config");
  for (const pugi::xml_node node : config.children("object")) {
    BambuSettings::Object& object = result.objects[node.attribute("id").as_uint()];
    object.name = Setting(node, "name");
    object.filament = FilamentSetting(node);
    for (const pugi::xml_node part : node.children("part")) {
      object.parts[part.attribute("id").as_uint()] = {
          std::string(Setting(part, "name")), RoleFor(part.attribute("subtype").as_string()),
          FilamentSetting(part)};
    }
  }
  for (const pugi::xml_node node : config.children("plate")) {
    const std::size_t index = result.plates.size();
    if (index == kMaxPlates) {
      throw LoadFailure(Kind::kTooLarge);
    }
    result.plates.push_back({std::string(Setting(node, "plater_name"))});
    for (const pugi::xml_node copy : node.children("model_instance")) {
      const auto object = ToNumber<std::uint32_t>(Setting(copy, "object_id"));
      const auto number = ToNumber<std::size_t>(Setting(copy, "instance_id"));
      if (object && number) {
        result.plate_of_copy[{*object, *number}] = index;
      }
    }
  }
  return result;
}

// Reads filament colors and the size of the plate. What is missing or odd keeps its default, since
// the shapes can be shown without it.
void ApplyProjectSettings(const std::string& text, Scene& scene) {
  const nlohmann::json settings = nlohmann::json::parse(text, nullptr, false);
  if (!settings.is_object()) {
    return;
  }
  const auto strings = [&settings](const char* key) {
    std::vector<std::string> result;
    const auto found = settings.find(key);
    if (found != settings.end() && found->is_array()) {
      for (const nlohmann::json& value : *found) {
        result.push_back(value.is_string() ? value.get<std::string>() : std::string());
      }
    }
    return result;
  };
  for (const std::string& color : strings("filament_colour")) {
    scene.filaments.push_back(ParseColor(color).value_or(Color{128, 128, 128, 255}));
  }
  // The corners of the plate, such as "0x0", "256x0", "256x256" and "0x256".
  double width = 0;
  double depth = 0;
  for (const std::string& corner : strings("printable_area")) {
    const std::size_t separator = corner.find('x');
    const auto matrix = separator == std::string::npos
                            ? std::nullopt
                            : ParseTransform("0 0 0 0 0 0 0 0 0 " + corner.substr(0, separator) +
                                             " " + corner.substr(separator + 1) + " 0");
    if (matrix) {
      width = std::max(width, matrix->at(0, 3));
      depth = std::max(depth, matrix->at(1, 3));
    }
  }
  constexpr double kSmallestMm = 10;
  constexpr double kLargestMm = 10'000;
  if (std::min(width, depth) >= kSmallestMm && std::max(width, depth) <= kLargestMm) {
    scene.plate_width_mm = width;
    scene.plate_depth_mm = depth;
  }
}

class Loader {
 public:
  Loader(Package& package, LoadProgress& progress) : package_(package), progress_(progress) {}

  LoadedProject Load();

 private:
  struct Geometry {
    MeshPtr mesh;  // Null if the object has no triangles.
    SurfaceColorsPtr surface;
  };

  // A shape inside an object, with everything that the 3MF part of the file says about it.
  struct Shape {
    Geometry geometry;
    Matrix4 transform;
    std::string name;
    std::optional<Color> color;
    std::uint32_t object_id = 0;
  };

  std::string RootPartName();
  ModelPart& Parsed(const std::string& part_name);
  void Collect(const std::string& part_name, std::uint32_t object_id, const Matrix4& transform,
               int depth, std::vector<Shape>& shapes);
  const Geometry& GeometryFor(const std::string& part_name, std::uint32_t object_id);
  std::size_t PlateFor(const Scene& scene, const std::vector<Shape>& shapes,
                       const Matrix4& transform) const;
  Object MakeObject(std::uint32_t id, const std::string& name, std::vector<Shape> shapes) const;

  Package& package_;
  LoadProgress& progress_;
  std::uint64_t bytes_read_ = 0;
  std::uint64_t bytes_total_ = 1;
  std::map<std::string, ModelPart> parsed_;
  std::map<std::pair<std::string, std::uint32_t>, Geometry> geometries_;
  std::size_t shape_count_ = 0;
  BambuSettings bambu_;
  PrimitiveRecords primitives_;
};

std::string Loader::RootPartName() {
  constexpr std::string_view kType = "http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel";
  if (const auto text = package_.Read("_rels/.rels")) {
    pugi::xml_document document;
    if (document.load_buffer(text->data(), text->size())) {
      for (const pugi::xml_node node : document.document_element().children()) {
        if (node.attribute("Type").as_string() == kType) {
          const std::string_view target = node.attribute("Target").as_string();
          return std::string(target.starts_with('/') ? target.substr(1) : target);
        }
      }
    }
  }
  return "3D/3dmodel.model";
}

ModelPart& Loader::Parsed(const std::string& part_name) {
  const auto existing = parsed_.find(part_name);
  if (existing != parsed_.end()) {
    return existing->second;
  }
  ModelParser parser;
  const bool complete = package_.ReadInPieces(part_name, [&](std::string_view piece) {
    bytes_read_ += piece.size();
    progress_.fraction =
        std::min(1.0, static_cast<double>(bytes_read_) / static_cast<double>(bytes_total_));
    return !progress_.canceled && parser.Add(piece);
  });
  if (progress_.canceled) {
    throw LoadFailure(Kind::kCanceled);
  }
  if (auto error = parser.Finish()) {
    if (error->kind == Kind::kDamaged) {
      error->detail = part_name;
    }
    throw LoadFailure(error->kind, std::move(error->detail));
  }
  if (!complete) {
    throw LoadFailure(Kind::kDamaged, part_name);
  }
  return parsed_.emplace(part_name, std::move(parser.result())).first->second;
}

const Loader::Geometry& Loader::GeometryFor(const std::string& part_name, std::uint32_t object_id) {
  const auto [entry, is_new] = geometries_.try_emplace({part_name, object_id});
  Geometry& result = entry->second;
  if (is_new) {
    ModelPart& part = Parsed(part_name);
    ModelPart::Object& object = part.objects.at(object_id);
    if (object.triangles.empty()) {
      return result;
    }
    if (part.unit_mm != 1) {
      for (Vec3f& vertex : object.vertices) {
        vertex = ToFloat(ToDouble(vertex) * part.unit_mm);
      }
    }
    Mesh::CreateResult mesh = Mesh::Create(std::move(object.vertices), std::move(object.triangles));
    if (!std::holds_alternative<MeshPtr>(mesh)) {
      throw LoadFailure(
          std::get<MeshError>(mesh) == MeshError::kTooLarge ? Kind::kTooLarge : Kind::kDamaged,
          part_name);
    }
    result.mesh = std::get<MeshPtr>(std::move(mesh));

    SurfaceColors surface = std::move(object.surface);
    for (const ModelPart::TriangleColors& triangle : object.triangle_colors) {
      const auto group = part.colors.find(triangle.group);
      if (group == part.colors.end() ||
          std::ranges::max(triangle.indices) >= group->second.size()) {
        continue;  // Such as a texture, which isn't supported.
      }
      const std::vector<Color>& colors = group->second;
      surface.corners.push_back({triangle.triangle,
                                 {colors[triangle.indices[0]], colors[triangle.indices[1]],
                                  colors[triangle.indices[2]]}});
    }
    if (!surface.empty()) {
      result.surface = std::make_shared<const SurfaceColors>(std::move(surface));
    }
  }
  return result;
}

// Transforms in a file have its unit. Only the part that moves depends on it.
Matrix4 InMillimeters(Matrix4 transform, double unit_mm) {
  for (std::size_t row = 0; row < 3; ++row) {
    transform.at(row, 3) *= unit_mm;
  }
  return transform;
}

void Loader::Collect(const std::string& part_name, std::uint32_t object_id,
                     const Matrix4& transform, int depth, std::vector<Shape>& shapes) {
  if (depth > kMaxDepth) {
    throw LoadFailure(Kind::kDamaged, part_name);
  }
  const ModelPart& part = Parsed(part_name);
  const auto found = part.objects.find(object_id);
  if (found == part.objects.end()) {
    throw LoadFailure(Kind::kDamaged, part_name);
  }
  const ModelPart::Object& object = found->second;
  if (++shape_count_ > kMaxParts) {
    throw LoadFailure(Kind::kTooLarge);
  }
  for (const ModelPart::Component& component : object.components) {
    Collect(component.path.empty() ? part_name : component.path, component.object_id,
            transform * InMillimeters(component.transform, part.unit_mm), depth + 1, shapes);
  }
  if (!object.components.empty()) {
    return;
  }
  Shape shape{GeometryFor(part_name, object_id), transform, object.name, std::nullopt, object_id};
  if (shape.geometry.mesh == nullptr) {
    return;
  }
  if (object.color) {
    const auto group = part.colors.find(object.color->group);
    if (group != part.colors.end() && object.color->index < group->second.size()) {
      shape.color = group->second[object.color->index];
    }
  }
  shapes.push_back(std::move(shape));
}

// The plate that holds the middle of the shapes, or else the nearest.
std::size_t Loader::PlateFor(const Scene& scene, const std::vector<Shape>& shapes,
                             const Matrix4& transform) const {
  Bounds bounds =
      shapes.front().geometry.mesh->bounds().Transformed(transform * shapes.front().transform);
  for (const Shape& shape : shapes) {
    bounds =
        bounds.MergedWith(shape.geometry.mesh->bounds().Transformed(transform * shape.transform));
  }
  Vec3d middle = bounds.center();
  middle.z = 0;
  const Vec3d plate_middle{scene.plate_width_mm / 2, scene.plate_depth_mm / 2, 0};
  std::size_t nearest = 0;
  for (std::size_t i = 1; i < scene.plates.size(); ++i) {
    if (Length(scene.PlateOrigin(i) + plate_middle - middle) <
        Length(scene.PlateOrigin(nearest) + plate_middle - middle)) {
      nearest = i;
    }
  }
  return nearest;
}

Object Loader::MakeObject(std::uint32_t id, const std::string& name,
                          std::vector<Shape> shapes) const {
  const auto settings = bambu_.objects.find(id);
  const bool has_settings = settings != bambu_.objects.end();
  Object object;
  object.name = has_settings && !settings->second.name.empty() ? settings->second.name : name;
  for (Shape& shape : shapes) {
    Part part{
        std::move(shape.name), PartRole::kNormal, std::move(shape.geometry.mesh),   shape.transform,
        std::nullopt,          shape.color,       std::move(shape.geometry.surface)};
    const auto primitive = primitives_.find(shape.object_id);
    if (primitive != primitives_.end() && part.surface == nullptr &&
        HashOf(*part.mesh) == primitive->second.mesh_hash) {
      part.primitive = primitive->second.primitive;
    }
    if (has_settings) {
      part.filament = settings->second.filament;
      const auto part_settings = settings->second.parts.find(shape.object_id);
      if (part_settings != settings->second.parts.end()) {
        part.role = part_settings->second.role;
        if (!part_settings->second.name.empty()) {
          part.name = part_settings->second.name;
        }
        if (part_settings->second.filament) {
          part.filament = part_settings->second.filament;
        }
      }
    }
    if (object.name.empty()) {
      object.name = part.name;
    }
    object.parts.push_back(std::move(part));
  }
  return object;
}

LoadedProject Loader::Load() {
  bytes_total_ = 1;
  for (const std::string& name : package_.part_names()) {
    if (name.ends_with(".model")) {
      bytes_total_ += package_.UnpackedSize(name);
    }
  }
  const std::string root_name = RootPartName();
  if (package_.UnpackedSize(root_name) == 0) {
    throw LoadFailure(Kind::kNoModel);
  }
  const ModelPart& root = Parsed(root_name);

  LoadedProject result;
  const auto application = root.metadata.find("Application");
  if (application != root.metadata.end()) {
    result.is_own_project = IsOwnProject(application->second, package_.part_names());
  }
  if (application != root.metadata.end() && application->second.starts_with(kBambuApplication)) {
    result.is_bambu_project = true;
    // Such as "02.07.01.02".
    const std::string_view version =
        std::string_view(application->second).substr(kBambuApplication.size());
    const std::size_t dot = version.find('.');
    const auto major = ToNumber<int>(version.substr(0, dot));
    const auto minor =
        dot == std::string_view::npos
            ? std::nullopt
            : ToNumber<int>(version.substr(dot + 1, version.find('.', dot + 1) - dot - 1));
    result.is_from_newer_version =
        !major || !minor || std::pair(*major, *minor) > kNewestTestedVersion;
    if (const auto text = package_.Read(kModelSettings)) {
      bambu_ = ParseModelSettings(*text);
    }
    if (const auto text = package_.Read(kProjectSettings)) {
      ApplyProjectSettings(*text, result.scene);
    }
  }
  if (const auto text = package_.Read(kOwnDataName)) {
    primitives_ = ParsePrimitiveRecords(*text);
  }
  Scene& scene = result.scene;
  if (!bambu_.plates.empty()) {
    scene.plates = bambu_.plates;
  }

  // Copies of an object are items that refer to the same one.
  struct Entry {
    std::size_t index = 0;
    std::vector<Shape> shapes;
  };
  std::map<std::pair<std::string, std::uint32_t>, Entry> entries;
  for (const ModelPart::Item& item : root.items) {
    const std::string part_name = item.path.empty() ? root_name : item.path;
    const auto [found, is_new] = entries.try_emplace({part_name, item.object_id});
    Entry& entry = found->second;
    if (is_new) {
      Collect(part_name, item.object_id, Matrix4(), 0, entry.shapes);
      if (!entry.shapes.empty()) {
        entry.index = scene.objects.size();
        scene.objects.push_back(MakeObject(
            item.object_id, Parsed(part_name).objects.at(item.object_id).name, entry.shapes));
      }
    }
    if (entry.shapes.empty()) {
      continue;
    }
    std::vector<Instance>& instances = scene.objects[entry.index].instances;
    const Matrix4 world = InMillimeters(item.transform, root.unit_mm);
    const auto listed = bambu_.plate_of_copy.find({item.object_id, instances.size()});
    const std::size_t plate = listed != bambu_.plate_of_copy.end()
                                  ? listed->second
                                  : PlateFor(scene, entry.shapes, world);
    instances.push_back({plate, Matrix4::Translation(scene.PlateOrigin(plate) * -1) * world});
    if (instances.size() > kMaxParts) {
      throw LoadFailure(Kind::kTooLarge);
    }
  }
  if (scene.objects.empty()) {
    throw LoadFailure(Kind::kNothingToShow);
  }
  progress_.fraction = 1;
  return result;
}

Kind KindFor(PackageError error) {
  switch (error) {
    case PackageError::kCannotOpen:
      return Kind::kCannotOpen;
    case PackageError::kNotAZip:
      return Kind::kNotAPackage;
    case PackageError::kTooLarge:
      return Kind::kTooLarge;
    default:
      return Kind::kDamaged;
  }
}

}  // namespace

std::variant<LoadedProject, LoadError> LoadProject(const std::filesystem::path& path,
                                                   LoadProgress& progress) {
  try {
    // From before reading, so that a change while reading is noticed when saving.
    const std::optional<FileStamp> stamp = FileStamp::Of(path);
    std::variant<Package, PackageError> package = Package::Open(path);
    if (!std::holds_alternative<Package>(package)) {
      return LoadError{KindFor(std::get<PackageError>(package)), {}};
    }
    LoadedProject project = Loader(std::get<Package>(package), progress).Load();
    project.stamp = stamp.value_or(FileStamp{});
    return project;
  } catch (const LoadFailure& failure) {
    return failure.error();
  } catch (const std::bad_alloc&) {
    return LoadError{Kind::kOutOfMemory, {}};
  } catch (const std::exception&) {
    return LoadError{Kind::kDamaged, {}};
  }
}

}  // namespace mulciber
