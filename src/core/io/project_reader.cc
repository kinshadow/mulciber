#include "core/io/project_reader.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <memory>
#include <new>
#include <nlohmann/json.hpp>
#include <optional>
#include <pugixml.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/document/dimensions.h"
#include "core/document/palette.h"
#include "core/io/bambu_settings.h"
#include "core/io/model_parser.h"
#include "core/io/package.h"
#include "core/io/primitive_records.h"

namespace mulciber {
namespace {

using Kind = LoadError::Kind;

constexpr std::string_view kBambuApplication = "BambuStudio-";

// The newest version that sample projects were read from, as major and minor.
constexpr std::pair kNewestTestedVersion = {2, 7};

// Components can refer to objects with more components, which multiplies quickly.
constexpr int kMaxDepth = 32;
constexpr std::size_t kMaxParts = 100'000;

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

double NumberIn(const std::string& text) {
  const auto matrix = ParseTransform("0 0 0 0 0 0 0 0 0 " + text + " 0 0");
  return matrix ? matrix->at(0, 3) : 0;
}

// Text such as "0x0", "256x0", "256x256" and "0x256".
std::vector<Vec3d> ToCorners(const std::vector<std::string>& texts) {
  std::vector<Vec3d> result;
  for (const std::string& text : texts) {
    if (const std::size_t separator = text.find('x'); separator != std::string::npos) {
      result.push_back(
          {NumberIn(text.substr(0, separator)), NumberIn(text.substr(separator + 1)), 0});
    }
  }
  return result;
}

// Whether the corners are those of a round plate.
bool IsRound(const std::vector<Vec3d>& corners, const Vec3d& middle) {
  constexpr std::size_t kFewest = 8;
  const double radius = std::min(middle.x, middle.y);
  return corners.size() >= kFewest && std::ranges::all_of(corners, [&](const Vec3d& corner) {
           return std::abs(Length(corner - middle) - radius) < radius / 50;
         });
}

// Where the prime tower is on each plate.
struct TowerPlaces {
  std::vector<std::string> x;
  std::vector<std::string> y;
};

// Reads filament colors and the plate. What is missing or odd keeps its default, since the shapes
// can be shown without it.
void ApplyProjectSettings(const std::string& text, Scene& scene, TowerPlaces& towers) {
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
  towers = {strings("wipe_tower_x"), strings("wipe_tower_y")};
  const std::vector<Vec3d> corners = ToCorners(strings("printable_area"));
  Bed bed{0, 0};
  for (const Vec3d& corner : corners) {
    bed.width_mm = std::max(bed.width_mm, corner.x);
    bed.depth_mm = std::max(bed.depth_mm, corner.y);
  }
  bed.is_round = IsRound(corners, {bed.width_mm / 2, bed.depth_mm / 2, 0});
  if (const auto height = settings.find("printable_height");
      height != settings.end() && height->is_string()) {
    if (const double value = NumberIn(height->get<std::string>()); value > 0) {
      bed.height_mm = value;
    }
  }
  // The box around them may be larger, but is on the safe side.
  if (const std::vector<Vec3d> blocked = ToCorners(strings("bed_exclude_area"));
      blocked.size() >= 3) {
    Bounds area{blocked.front(), blocked.front()};
    for (const Vec3d& corner : blocked) {
      area = area.MergedWith({corner, corner});
    }
    if (area.size().x > 0 && area.size().y > 0) {
      bed.blocked.push_back(area);
    }
  }
  if (IsUsable(bed)) {
    scene.bed = bed;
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
    std::shared_ptr<const TriangleAttributes> attributes;
  };

  // A shape inside an object, with everything that the 3MF part of the file says about it.
  struct Shape {
    Geometry geometry;
    Matrix4 transform;
    std::string name;
    std::optional<Color> color;
    ProjectIndex::Key key;
    PartRole role = PartRole::kNormal;
  };

  // The entries of all objects in the package parts that go by place.
  struct Places {
    EntriesByPlace layer_heights;
    EntriesByPlace layer_ranges;
    EntriesByPlace brim_ears;
    EntriesByPlace cuts;
  };

  std::string RootPartName();
  ModelPart& Parsed(const std::string& part_name);
  void Collect(const std::string& part_name, std::uint32_t object_id, const Matrix4& transform,
               int depth, std::vector<Shape>& shapes);
  // Those that only Mulciber finds, such as holes.
  void AddOtherParts(const ProjectIndex::Key& key, std::vector<Shape>& shapes);
  const Geometry& GeometryFor(const std::string& part_name, std::uint32_t object_id);
  std::size_t PlateFor(const Scene& scene, const std::vector<Shape>& shapes,
                       const Matrix4& transform) const;
  // `place` counts from 1.
  Object MakeObject(const ProjectIndex::Key& key, const std::vector<Shape>& shapes,
                    std::size_t place);
  void ReadBambuSettings(LoadedProject& project, std::string_view version);
  void FinishIndex(const Scene& scene);

  Package& package_;
  LoadProgress& progress_;
  std::uint64_t bytes_read_ = 0;
  std::uint64_t bytes_total_ = 1;
  std::map<std::string, ModelPart> parsed_;
  std::map<std::pair<std::string, std::uint32_t>, Geometry> geometries_;
  std::size_t shape_count_ = 0;
  BambuSettings bambu_;
  Places places_;
  OwnData own_;
  std::shared_ptr<ProjectIndex> index_ = std::make_shared<ProjectIndex>();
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
    if (!object.other_attributes.empty()) {
      result.attributes =
          std::make_shared<const TriangleAttributes>(std::move(object.other_attributes));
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
  Shape shape{GeometryFor(part_name, object_id),
              transform,
              object.name,
              std::nullopt,
              {part_name, object_id},
              PartRole::kNormal};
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

void Loader::AddOtherParts(const ProjectIndex::Key& key, std::vector<Shape>& shapes) {
  for (const OtherPartRecord& record : own_.other_parts) {
    const auto& objects = Parsed(key.first).objects;
    const auto found = objects.find(record.mesh_object);
    if (record.object != key.second || found == objects.end()) {
      continue;
    }
    if (++shape_count_ > kMaxParts) {
      throw LoadFailure(Kind::kTooLarge);
    }
    const Geometry& geometry = GeometryFor(key.first, record.mesh_object);
    if (geometry.mesh == nullptr || HashOf(*geometry.mesh) != record.mesh_hash) {
      continue;
    }
    const std::size_t place = std::min(record.place, shapes.size());
    shapes.insert(shapes.begin() + static_cast<std::ptrdiff_t>(place),
                  {geometry,
                   record.transform,
                   found->second.name,
                   std::nullopt,
                   {key.first, record.mesh_object},
                   record.role});
  }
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
  const Vec3d plate_middle{scene.bed.width_mm / 2, scene.bed.depth_mm / 2, 0};
  std::size_t nearest = 0;
  for (std::size_t i = 1; i < scene.plates.size(); ++i) {
    if (Length(scene.PlateOrigin(i) + plate_middle - middle) <
        Length(scene.PlateOrigin(nearest) + plate_middle - middle)) {
      nearest = i;
    }
  }
  return nearest;
}

Object Loader::MakeObject(const ProjectIndex::Key& key, const std::vector<Shape>& shapes,
                          std::size_t place) {
  const auto found = bambu_.objects.find(key.second);
  const BambuSettings::Object* const settings =
      found != bambu_.objects.end() ? &found->second : nullptr;
  auto file_data = std::make_shared<ObjectFileData>();
  Object object;
  object.name = settings != nullptr && !settings->name.empty()
                    ? settings->name
                    : Parsed(key.first).objects.at(key.second).name;
  for (std::size_t i = 0; i < shapes.size(); ++i) {
    const Shape& shape = shapes[i];
    Part part;
    part.name = shape.name;
    part.mesh = shape.geometry.mesh;
    part.role = shape.role;
    part.transform = shape.transform;
    part.color = shape.color;
    part.surface = shape.geometry.surface;
    if (!index_->has_settings) {
      ReadFromOtherPrograms(part, own_.palette);
    }
    const auto primitive = own_.primitives.find(shape.key.second);
    if (primitive != own_.primitives.end() && HashOf(*part.mesh) == primitive->second.mesh_hash) {
      part.primitive = primitive->second.primitive;
    }
    const auto text = own_.texts.find(shape.key.second);
    if (text != own_.texts.end() && part.surface == nullptr &&
        HashOf(*part.mesh) == text->second.mesh_hash) {
      part.text = text->second.text;
    }
    const auto outline = own_.outlines.find(shape.key.second);
    if (outline != own_.outlines.end() && HashOf(*part.mesh) == outline->second.mesh_hash) {
      part.outline = outline->second.outline;
    }
    const BambuSettings::Part* const part_settings =
        settings != nullptr ? settings->Find(i, shape.key.second) : nullptr;
    if (settings != nullptr) {
      part.filament = settings->filament;
    }
    if (part_settings != nullptr) {
      part.role = part_settings->role;
      if (!part_settings->name.empty()) {
        part.name = part_settings->name;
      }
      if (part_settings->filament) {
        // Bambu Studio doesn't look at that of a part which is alone.
        part.filament = shapes.size() > 1 ? *part_settings->filament : part.filament.value_or(0);
      }
    }
    if (object.name.empty()) {
      object.name = part.name;
    }
    part.file_data = std::make_shared<const PartFileData>(
        PartFileData{part.mesh, part.surface, shape.geometry.attributes,
                     part_settings != nullptr ? part_settings->text : std::string()});
    index_->meshes.try_emplace(ProjectIndex::ShapeOf(part), shape.key);
    file_data->shape.emplace_back(part.mesh, part.transform);
    object.parts.push_back(std::move(part));
  }
  if (settings != nullptr) {
    file_data->settings = settings->text;
    file_data->part_assembly = settings->assembly;
  }
  const auto entry = [place](const EntriesByPlace& entries) {
    const auto text = entries.find(place);
    return text != entries.end() ? text->second : std::string();
  };
  file_data->layer_heights = entry(places_.layer_heights);
  file_data->layer_ranges = entry(places_.layer_ranges);
  file_data->brim_ears = entry(places_.brim_ears);
  file_data->cut = entry(places_.cuts);
  index_->objects.push_back(key);
  index_->copies.emplace_back();
  object.file_data = std::move(file_data);
  return object;
}

void Loader::ReadBambuSettings(LoadedProject& project, std::string_view version) {
  project.is_bambu_project = true;
  // Such as "02.07.01.02".
  const std::size_t dot = version.find('.');
  const auto major = ToNumber<int>(version.substr(0, dot));
  const auto minor =
      dot == std::string_view::npos
          ? std::nullopt
          : ToNumber<int>(version.substr(dot + 1, version.find('.', dot + 1) - dot - 1));
  project.is_from_newer_version =
      !major || !minor || std::pair(*major, *minor) > kNewestTestedVersion;
  if (const auto text = package_.Read(kModelSettings)) {
    auto settings = ParseModelSettings(*text);
    if (!settings) {
      throw LoadFailure(Kind::kDamaged, std::string(kModelSettings));
    }
    bambu_ = *std::move(settings);
    index_->has_settings = true;
  }
  TowerPlaces towers;
  if (const auto text = package_.Read(kProjectSettings)) {
    ApplyProjectSettings(*text, project.scene, towers);
  }
  const auto place = [](const std::vector<std::string>& places, std::size_t plate) {
    const bool is_number = plate < places.size() &&
                           places[plate].find_first_not_of("0123456789.+-eE") == std::string::npos;
    return is_number ? places[plate] : std::string();
  };
  const auto layers = ParseCustomLayers(package_.Read(kCustomLayers).value_or(""));
  for (std::size_t i = 0; i < bambu_.plates.size(); ++i) {
    PlateFileData data = *bambu_.plates[i].file_data;
    data.tower_x = place(towers.x, i);
    data.tower_y = place(towers.y, i);
    if (const auto found = layers.find(i); found != layers.end()) {
      data.custom_layers = found->second;
    }
    bambu_.plates[i].file_data = std::make_shared<const PlateFileData>(std::move(data));
  }
  places_ = {ParseLines(package_.Read(kLayerHeights).value_or("")),
             ParseElements(package_.Read(kLayerRanges).value_or("")),
             ParseLines(package_.Read(kBrimEars).value_or("")),
             ParseElements(package_.Read(kCutInformation).value_or(""))};
}

// Notes what only the parsed files tell.
void Loader::FinishIndex(const Scene& scene) {
  ProjectIndex& index = *index_;
  index.scene = scene;
  for (const auto& [name, part] : parsed_) {
    for (const auto& [id, object] : part.objects) {
      std::vector<ProjectIndex::Key>& components = index.components[{name, id}];
      for (const ModelPart::Component& component : object.components) {
        components.emplace_back(component.path.empty() ? name : component.path,
                                component.object_id);
      }
      index.largest_id = std::max(index.largest_id, id);
    }
    for (const auto& [id, colors] : part.colors) {
      index.largest_id = std::max(index.largest_id, id);
    }
  }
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
  index_->root_name = root_name;
  const ModelPart& root = Parsed(root_name);

  LoadedProject result;
  const auto application = root.metadata.find("Application");
  if (application != root.metadata.end()) {
    result.is_own_project = IsOwnProject(application->second, package_.part_names());
    if (application->second.starts_with(kBambuApplication)) {
      ReadBambuSettings(result,
                        std::string_view(application->second).substr(kBambuApplication.size()));
    }
  }
  if (const auto text = package_.Read(kOwnDataName)) {
    own_ = ParseOwnData(*text);
    if (!result.is_own_project) {
      own_.other_parts.clear();  // Another program changed the file, and didn't know about them.
    }
  }
  Scene& scene = result.scene;
  if (!bambu_.plates.empty()) {
    scene.plates = bambu_.plates;
  } else if (!index_->has_settings) {
    scene.plates = own_.plates;
    scene.bed = own_.bed;
    scene.filaments = own_.palette;
    scene.has_palette = !own_.palette.empty();
  }
  // What Mulciber leaves out is the usual one.
  result.has_bed =
      index_->has_settings || result.is_own_project || own_.bed != Bed{} || own_.HasPlates();

  // Copies of an object are items that refer to the same one.
  struct Entry {
    std::size_t index = 0;
    std::vector<Shape> shapes;
  };
  std::map<ProjectIndex::Key, Entry> entries;
  for (std::size_t number = 0; number < root.items.size(); ++number) {
    const ModelPart::Item& item = root.items[number];
    const ProjectIndex::Key key(item.path.empty() ? root_name : item.path, item.object_id);
    const auto [found, is_new] = entries.try_emplace(key);
    Entry& entry = found->second;
    if (is_new) {
      Collect(key.first, key.second, Matrix4(), 0, entry.shapes);
      if (!entry.shapes.empty()) {
        AddOtherParts(key, entry.shapes);
        entry.index = scene.objects.size();
        scene.objects.push_back(MakeObject(key, entry.shapes, entries.size()));
      }
    }
    if (entry.shapes.empty()) {
      continue;
    }
    std::vector<Instance>& instances = scene.objects[entry.index].instances;
    const Matrix4 world = InMillimeters(item.transform, root.unit_mm);
    const auto listed = bambu_.copies.find({item.object_id, instances.size()});
    const bool is_listed = listed != bambu_.copies.end();
    const std::optional<std::size_t> listed_plate = is_listed ? listed->second.plate : std::nullopt;
    const std::size_t plate = listed_plate ? *listed_plate : PlateFor(scene, entry.shapes, world);
    auto file_data = std::make_shared<InstanceFileData>();
    file_data->printable = item.printable;
    if (is_listed) {
      file_data->plate_entry = listed->second.text;
      file_data->assembly = listed->second.assembly;
    }
    index_->copies[entry.index].push_back(
        {plate, number, is_listed ? listed->second.number : std::string()});
    instances.push_back(
        {plate, Matrix4::Translation(scene.PlateOrigin(plate) * -1) * world, std::move(file_data)});
    if (instances.size() > kMaxParts) {
      throw LoadFailure(Kind::kTooLarge);
    }
  }
  const auto is_gcode = [](const std::string& name) { return name.ends_with(".gcode"); };
  if (scene.objects.empty()) {
    throw LoadFailure(std::ranges::any_of(package_.part_names(), is_gcode) ? Kind::kOnlySliced
                                                                           : Kind::kNothingToShow);
  }
  FinishIndex(scene);
  if (!own_.dimensions.empty()) {
    std::map<std::uint32_t, ObjectId> ids;
    for (const auto& [key, entry] : entries) {
      if (!entry.shapes.empty()) {
        const ObjectId id{entry.index + 1};
        scene.objects[entry.index].id = id;
        ids.try_emplace(key.second, id);
      }
    }
    for (const DimensionRecord& record : own_.dimensions) {
      Dimension dimension = record.dimension;
      for (std::size_t i = 0; i < record.objects.size(); ++i) {
        const auto id = ids.find(record.objects.at(i));
        dimension.ends.at(i).copy.object = id != ids.end() ? id->second : ObjectId{};
      }
      // Another program may have changed the meshes.
      if (IsAttached(scene, dimension)) {
        scene.dimensions.push_back(dimension);
      }
    }
  }
  if (index_->has_settings) {
    index_->sliced_plates = bambu_.SlicedPlates(package_.part_names());
  }
  result.index = index_;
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
