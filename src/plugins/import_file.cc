#include "plugins/import_file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <span>
#include <string_view>
#include <utility>

#include "mulciber_plugin.h"
#include "plugins/worker_process.h"
#include "plugins/worker_protocol.h"

namespace mulciber {
namespace {

using Kind = LoadError::Kind;

// Reads the answer of one plugin to one file.
class Import {
 public:
  Import(WorkerProcess& worker, LoadProgress& progress, std::string file_name,
         std::uint64_t memory_limit)
      : worker_(worker),
        progress_(progress),
        file_name_(std::move(file_name)),
        memory_limit_(memory_limit) {}

  // Nothing if the plugin doesn't know the file.
  std::optional<ImportedFile> Run() {
    while (true) {
      const auto header = worker_.ReadItem<MessageHeader>();
      if (header.type != MessageType::kProgress) {
        received_ += kLengthOfOverhead;
      }
      if (header.length > memory_limit_ || received_ + header.length > memory_limit_) {
        throw PluginFailure(Kind::kOutOfMemory);
      }
      received_ += header.length;
      switch (header.type) {
        case MessageType::kNotMine:
          return std::nullopt;
        case MessageType::kUnit:
          ReadUnit(header.length);
          break;
        case MessageType::kUp:
          ReadUp(header.length);
          break;
        case MessageType::kCopy:
          ReadCopy(header.length);
          break;
        case MessageType::kObject:
          ReadObject(header.length);
          break;
        case MessageType::kPart:
          ReadPart(header.length);
          break;
        case MessageType::kProgress:
          Expect(header.length == sizeof(double));
          if (const auto fraction = worker_.ReadItem<double>(); std::isfinite(fraction)) {
            progress_.fraction = std::clamp(fraction, 0.0, 1.0);
          }
          break;
        case MessageType::kWarning:
          ReadWarning(header.length);
          break;
        case MessageType::kDone:
          worker_.ReadEnd(header.length);
          return Finish();
        default:
          Expect(false);
      }
    }
  }

 private:
  // Objects and their copies.
  static constexpr std::size_t kMaxPlaces = 100'000;
  // About what an object or part takes besides its contents.
  static constexpr std::uint64_t kLengthOfOverhead = 1024;

  static void Expect(bool condition) {
    if (!condition) {
      throw PluginFailure(Kind::kDamaged);
    }
  }

  void ReadUnit(std::uint64_t length) {
    Expect(length == sizeof(double));
    const auto millimeters = worker_.ReadItem<double>();
    Expect(std::isfinite(millimeters) && millimeters > 0);
    file_.millimeters_per_unit = millimeters;
  }

  void ReadUp(std::uint64_t length) {
    Expect(length == sizeof(std::int32_t));
    switch (worker_.ReadItem<std::int32_t>()) {
      case MULCIBER_UP_Z:
        turn_.reset();
        return;
      case MULCIBER_UP_Y:
        turn_ = TurnUp(Up::kY);
        return;
      case MULCIBER_UP_X:
        turn_ = TurnUp(Up::kX);
        return;
      case MULCIBER_UP_MINUS_Z:
        turn_ = TurnUp(Up::kMinusZ);
        return;
      case MULCIBER_UP_MINUS_Y:
        turn_ = TurnUp(Up::kMinusY);
        return;
      case MULCIBER_UP_MINUS_X:
        turn_ = TurnUp(Up::kMinusX);
        return;
      default:
        Expect(false);
    }
  }

  void ReadCopy(std::uint64_t length) {
    constexpr std::size_t kNumbers = 12;
    Expect(length == sizeof(std::uint64_t) + kNumbers * sizeof(double) &&
           place_count_ < kMaxPlaces);
    ++place_count_;
    const auto object = worker_.ReadItem<std::uint64_t>();
    const auto numbers = worker_.ReadItem<std::array<double, kNumbers>>();
    Expect(object < file_.scene.objects.size() &&
           std::ranges::all_of(numbers, [](double number) { return std::isfinite(number); }));
    Matrix4 transform;
    for (std::size_t i = 0; i < kNumbers; ++i) {
      transform.at(i / 4, i % 4) = numbers[i];
    }
    if (turn_) {
      const std::optional<Matrix4> back = turn_->Inverse();
      Expect(back.has_value());
      transform = *turn_ * transform * back.value_or(Matrix4());
    }
    // Something flat or endlessly small can't be changed later.
    Expect(transform.Inverse().has_value());
    Instance copy;
    copy.transform = transform;
    file_.scene.objects[static_cast<std::size_t>(object)].instances.push_back(copy);
  }

  void ReadObject(std::uint64_t length) {
    Expect(place_count_ < kMaxPlaces);
    ++place_count_;
    Object object;
    object.name = worker_.ReadShortText(length);
    object.instances = {{}};
    file_.scene.objects.push_back(std::move(object));
  }

  void ReadPart(std::uint64_t length) {
    constexpr std::uint64_t kMaxCount = std::numeric_limits<std::uint32_t>::max();
    Expect(length >= sizeof(PartHeader));
    const auto header = worker_.ReadItem<PartHeader>();
    Expect(header.object < file_.scene.objects.size() && header.vertex_count <= kMaxCount &&
           header.triangle_count <= kMaxCount);
    const std::uint64_t corner_colors = header.has_corner_colors != 0 ? header.triangle_count : 0;
    Expect(length == sizeof(PartHeader) + header.name_length + header.vertex_count * sizeof(Vec3f) +
                         header.triangle_count * sizeof(Triangle) +
                         corner_colors * sizeof(std::array<Color, 3>));
    Part part;
    part.name = worker_.ReadShortText(header.name_length);
    auto vertices = worker_.ReadList<Vec3f>(header.vertex_count);
    if (turn_) {
      for (Vec3f& vertex : vertices) {
        vertex = ToFloat(turn_->TransformPoint(ToDouble(vertex)));
      }
    }
    auto triangles = worker_.ReadList<Triangle>(header.triangle_count);
    if (header.has_color != 0) {
      part.color = Color{header.color[0], header.color[1], header.color[2], header.color[3]};
    }
    if (corner_colors > 0) {
      const auto colors = worker_.ReadList<std::array<Color, 3>>(corner_colors);
      auto surface = std::make_shared<SurfaceColors>();
      surface->corners.reserve(colors.size());
      for (std::size_t i = 0; i < colors.size(); ++i) {
        if (std::ranges::any_of(colors[i], [](const Color& color) { return color.alpha > 0; })) {
          surface->corners.push_back({static_cast<std::uint32_t>(i), colors[i]});
        }
      }
      if (!surface->empty()) {
        part.surface = std::move(surface);
      }
    }
    auto mesh = Mesh::Create(std::move(vertices), std::move(triangles));
    if (const auto* error = std::get_if<MeshError>(&mesh)) {
      Expect(*error == MeshError::kEmpty);
      return;  // Nothing to show.
    }
    part.mesh = std::get<MeshPtr>(std::move(mesh));
    file_.scene.objects[header.object].parts.push_back(std::move(part));
  }

  void ReadWarning(std::uint64_t length) {
    constexpr std::size_t kMaxWarnings = 20;
    std::string text = worker_.ReadShortText(length);
    if (file_.warnings.size() < kMaxWarnings) {
      file_.warnings.push_back(std::move(text));
    }
  }

  ImportedFile Finish() {
    std::vector<Object>& objects = file_.scene.objects;
    std::erase_if(objects, [](const Object& object) { return object.parts.empty(); });
    if (objects.empty()) {
      throw PluginFailure(Kind::kNothingToShow);
    }
    for (Object& object : objects) {
      if (object.name.empty()) {
        object.name = file_name_;
      }
      for (Part& part : object.parts) {
        if (part.name.empty()) {
          part.name = object.name;
        }
      }
    }
    progress_.fraction = 1;
    return std::move(file_);
  }

  WorkerProcess& worker_;
  LoadProgress& progress_;
  std::string file_name_;
  std::uint64_t memory_limit_;
  std::uint64_t received_ = 0;
  std::size_t place_count_ = 0;
  std::optional<Matrix4> turn_;  // Nothing if z is up.
  ImportedFile file_;
};

ImportedFile Read(const PluginList& plugins, const std::filesystem::path& path,
                  LoadProgress& progress, std::uint64_t memory_limit) {
  // Plugins for this extension are asked first. If one is quite sure, no others are.
  constexpr int kQuiteSure = 50;
  const std::string extension = ExtensionOf(path);
  std::vector<std::pair<const PluginInfo*, int>> tries;
  for (const PluginInfo* const plugin : plugins.Readers(extension)) {
    tries.emplace_back(plugin, kQuiteSure);
  }
  const std::size_t for_extension = tries.size();
  for (const PluginInfo& plugin : plugins.plugins()) {
    if (plugin.imports && !plugin.Reads(extension)) {
      tries.emplace_back(&plugin, kQuiteSure);
    }
  }
  // Then those for the extension once more, even if they aren't sure.
  for (std::size_t i = 0; i < for_extension; ++i) {
    tries.emplace_back(tries[i].first, 1);
  }
  for (const auto& [plugin, lowest_score] : tries) {
    WorkerProcess worker(plugins, *plugin, progress);
    worker.Start(std::array{std::string("import"), ToUtf8(plugin->library), ToUtf8(path), extension,
                            std::to_string(lowest_score), std::to_string(memory_limit)});
    if (auto result = Import(worker, progress, ToUtf8(path.stem()), memory_limit).Run()) {
      return *std::move(result);
    }
  }
  throw PluginFailure(Kind::kUnknownFormat);
}

Bounds BoundsOf(const Scene& scene) { return scene.WorldBounds().value_or(Bounds{}); }

// Null if the result is too large.
MeshPtr Scaled(const Mesh& mesh, double factor) {
  std::vector<Vec3f> vertices;
  vertices.reserve(mesh.vertices().size());
  std::ranges::transform(mesh.vertices(), std::back_inserter(vertices),
                         [factor](const Vec3f& v) { return ToFloat(ToDouble(v) * factor); });
  auto result =
      Mesh::Create(std::move(vertices), {mesh.triangles().begin(), mesh.triangles().end()});
  return std::holds_alternative<MeshPtr>(result) ? std::get<MeshPtr>(std::move(result)) : nullptr;
}

bool Scale(Scene& scene, double factor) {
  std::map<MeshPtr, MeshPtr> done;
  for (Object& object : scene.objects) {
    for (Part& part : object.parts) {
      MeshPtr& scaled = done[part.mesh];
      if (!scaled) {
        scaled = Scaled(*part.mesh, factor);
      }
      if (!scaled) {
        return false;
      }
      part.mesh = scaled;
    }
    for (Instance& instance : object.instances) {
      for (std::size_t row = 0; row < 3; ++row) {
        instance.transform.at(row, 3) *= factor;
      }
    }
  }
  return true;
}

}  // namespace

double ImportedFile::LargestSide() const {
  const Vec3d size = BoundsOf(scene).size();
  return std::max({size.x, size.y, size.z});
}

bool ImportedFile::NeedsUnit() const {
  constexpr double kSmallest = 1;
  constexpr double kLargest = 2000;
  const double side = LargestSide();
  return !millimeters_per_unit && (side < kSmallest || side > kLargest);
}

std::variant<ImportedFile, LoadError> ImportFile(const PluginList& plugins,
                                                 const std::filesystem::path& path,
                                                 LoadProgress& progress,
                                                 const ImportOptions& options) {
  try {
    return Read(plugins, path, progress,
                options.memory_limit > 0 ? options.memory_limit : DefaultMemoryLimit());
  } catch (const PluginFailure& failure) {
    return failure.error();
  } catch (const std::bad_alloc&) {
    return LoadError{Kind::kOutOfMemory, {}};
  } catch (const std::exception&) {
    return LoadError{Kind::kDamaged, {}};
  }
}

Matrix4 TurnUp(Up up) {
  // What becomes x, y and z.
  using Rows = std::array<Vec3d, 3>;
  const Rows rows = [up]() -> Rows {
    switch (up) {
      case Up::kY:
        return {{{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}};
      case Up::kX:
        return {{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}};
      case Up::kMinusZ:
        return {{{1, 0, 0}, {0, -1, 0}, {0, 0, -1}}};
      case Up::kMinusY:
        return {{{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}};
      case Up::kMinusX:
        return {{{0, 0, 1}, {0, 1, 0}, {-1, 0, 0}}};
      case Up::kZ:
        break;
    }
    return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  }();
  Matrix4 result;
  for (std::size_t row = 0; row < 3; ++row) {
    result.at(row, 0) = rows[row].x;
    result.at(row, 1) = rows[row].y;
    result.at(row, 2) = rows[row].z;
  }
  return result;
}

Scene PlaceImported(const ImportedFile& file, double millimeters_per_unit, Up up) {
  Scene scene = file.scene;
  if (millimeters_per_unit != 1 && !Scale(scene, millimeters_per_unit)) {
    scene = file.scene;
  }
  if (up != Up::kZ) {
    const Matrix4 turn = TurnUp(up);
    for (Object& object : scene.objects) {
      for (Instance& instance : object.instances) {
        instance.transform = turn * instance.transform;
      }
    }
  }
  const Bounds bounds = BoundsOf(scene);
  const Vec3d middle = bounds.center();
  const Matrix4 move = Matrix4::Translation(
      {scene.bed.width_mm / 2 - middle.x, scene.bed.depth_mm / 2 - middle.y, -bounds.minimum.z});
  for (Object& object : scene.objects) {
    for (Instance& instance : object.instances) {
      instance.transform = move * instance.transform;
    }
  }
  return scene;
}

}  // namespace mulciber
