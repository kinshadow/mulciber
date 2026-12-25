#include "plugins/import_file.h"

#include <QByteArray>
#include <QProcess>
#include <QString>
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
#include "platform/process.h"
#include "plugins/worker_protocol.h"

namespace mulciber {
namespace {

using Kind = LoadError::Kind;

std::string ToUtf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return {text.begin(), text.end()};
}

// Thrown and caught only in this file, since it can arise deep in reading a message.
class ImportFailure : public std::exception {
 public:
  explicit ImportFailure(Kind kind, std::string detail = {}) : error_{kind, std::move(detail)} {}
  const char* what() const noexcept override { return "import failed"; }
  const LoadError& error() const { return error_; }

 private:
  LoadError error_;
};

// A running mulciber_worker. Nothing that comes from it is trusted.
class Worker {
 public:
  Worker(const std::filesystem::path& program, const PluginInfo& plugin, LoadProgress& progress)
      : plugin_(plugin), progress_(progress) {
    process_.setProgram(QString::fromStdU16String(program.u16string()));
  }
  Worker(const Worker&) = delete;
  Worker& operator=(const Worker&) = delete;
  ~Worker() { Stop(); }

  void Start(std::span<const std::string> fields) {
    process_.start();
    if (!process_.waitForStarted()) {
      throw ImportFailure(Kind::kNoWorker);
    }
    QByteArray text;
    for (const std::string& field : fields) {
      text.append(field.data(), static_cast<qsizetype>(field.size())).append('\0');
    }
    const auto length = static_cast<std::uint64_t>(text.size());
    process_.write(reinterpret_cast<const char*>(&length), sizeof(length));
    process_.write(text);
  }

  void Read(std::span<std::byte> bytes) {
    constexpr int kWaitMs = 50;
    while (!bytes.empty()) {
      if (progress_.canceled) {
        throw ImportFailure(Kind::kCanceled);
      }
      const qint64 count =
          process_.read(reinterpret_cast<char*>(bytes.data()), static_cast<qint64>(bytes.size()));
      if (count > 0) {
        bytes = bytes.subspan(static_cast<std::size_t>(count));
        continue;
      }
      // Whatever the plugin prints would otherwise pile up.
      process_.readAllStandardError();
      if (process_.state() == QProcess::NotRunning && process_.bytesAvailable() == 0) {
        ThrowEnd();
      }
      process_.waitForReadyRead(kWaitMs);
    }
  }

  template <typename Item>
  Item ReadItem() {
    Item item{};
    Read(std::as_writable_bytes(std::span(&item, 1)));
    return item;
  }

  // Takes memory only as fast as data arrives, whatever `count` says.
  template <typename Item, typename Container = std::vector<Item>>
  Container ReadList(std::uint64_t count) {
    constexpr std::uint64_t kStep = (4 << 20) / sizeof(Item);
    Container result;
    while (result.size() < count) {
      const std::size_t start = result.size();
      const std::uint64_t step = std::min(kStep, count - start);
      if (start + step > result.capacity()) {
        result.reserve(static_cast<std::size_t>(
            std::min(count, std::max<std::uint64_t>(start + step, std::uint64_t{start} * 2))));
      }
      result.resize(start + static_cast<std::size_t>(step));
      Read(std::as_writable_bytes(std::span(result).subspan(start)));
    }
    return result;
  }

  std::string ReadText(std::uint64_t length) { return ReadList<char, std::string>(length); }

 private:
  [[noreturn]] void ThrowEnd() const {
    if (process_.exitStatus() == QProcess::NormalExit) {
      switch (process_.exitCode()) {
        case kExitTooMuchMemory:
          throw ImportFailure(Kind::kOutOfMemory);
        case kExitBadPlugin:
          throw ImportFailure(Kind::kBadPlugin, plugin_.name);
        default:
          break;
      }
    }
    throw ImportFailure(Kind::kPluginCrashed, plugin_.name);
  }

  // Asks it to stop, and ends it if it doesn't.
  void Stop() {
    constexpr int kTimeToStopMs = 2'000;
    if (process_.state() == QProcess::NotRunning) {
      return;
    }
    process_.closeWriteChannel();
    if (!process_.waitForFinished(kTimeToStopMs)) {
      process_.kill();
      process_.waitForFinished();
    }
  }

  const PluginInfo& plugin_;
  LoadProgress& progress_;
  QProcess process_;
};

// Reads the answer of one plugin to one file.
class Import {
 public:
  Import(Worker& worker, LoadProgress& progress, std::string file_name, std::uint64_t memory_limit)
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
        throw ImportFailure(Kind::kOutOfMemory);
      }
      received_ += header.length;
      switch (header.type) {
        case MessageType::kNotMine:
          return std::nullopt;
        case MessageType::kUnit:
          ReadUnit(header.length);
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
          ReadEnd(header.length);
          return Finish();
        default:
          Expect(false);
      }
    }
  }

 private:
  static constexpr std::uint64_t kMaxTextLength = 64 << 10;
  // About what an object or part takes besides its contents.
  static constexpr std::uint64_t kLengthOfOverhead = 1024;

  static void Expect(bool condition) {
    if (!condition) {
      throw ImportFailure(Kind::kDamaged);
    }
  }

  // Control characters could change how a list looks.
  std::string ReadShortText(std::uint64_t length) {
    Expect(length <= kMaxTextLength);
    std::string text = worker_.ReadText(length);
    std::ranges::replace_if(text, [](char c) { return static_cast<unsigned char>(c) < 0x20; }, ' ');
    return text;
  }

  void ReadUnit(std::uint64_t length) {
    Expect(length == sizeof(double));
    const auto millimeters = worker_.ReadItem<double>();
    Expect(std::isfinite(millimeters) && millimeters > 0);
    file_.millimeters_per_unit = millimeters;
  }

  void ReadObject(std::uint64_t length) {
    constexpr std::size_t kMaxObjects = 100'000;
    Expect(file_.scene.objects.size() < kMaxObjects);
    Object object;
    object.name = ReadShortText(length);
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
    part.name = ReadShortText(header.name_length);
    auto vertices = worker_.ReadList<Vec3f>(header.vertex_count);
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
    std::string text = ReadShortText(length);
    if (file_.warnings.size() < kMaxWarnings) {
      file_.warnings.push_back(std::move(text));
    }
  }

  void ReadEnd(std::uint64_t length) {
    Expect(length >= sizeof(MulciberStatus));
    const auto status = worker_.ReadItem<MulciberStatus>();
    std::string message = ReadShortText(length - sizeof(status));
    switch (status) {
      case MULCIBER_OK:
        return;
      case MULCIBER_CANNOT_READ:
        throw ImportFailure(Kind::kCannotOpen);
      case MULCIBER_OUT_OF_MEMORY:
        throw ImportFailure(Kind::kOutOfMemory);
      case MULCIBER_CANCELED:
        throw ImportFailure(Kind::kCanceled);
      default:
        throw ImportFailure(Kind::kImportFailed, std::move(message));
    }
  }

  ImportedFile Finish() {
    std::vector<Object>& objects = file_.scene.objects;
    std::erase_if(objects, [](const Object& object) { return object.parts.empty(); });
    if (objects.empty()) {
      throw ImportFailure(Kind::kNothingToShow);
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

  Worker& worker_;
  LoadProgress& progress_;
  std::string file_name_;
  std::uint64_t memory_limit_;
  std::uint64_t received_ = 0;
  ImportedFile file_;
};

std::string ExtensionOf(const std::filesystem::path& path) {
  const QString extension = QString::fromStdU16String(path.extension().u16string());
  return extension.mid(1).toLower().toStdString();
}

std::uint64_t DefaultMemoryLimit() {
  constexpr std::uint64_t kIfUnknown = std::uint64_t{4} << 30;
  const std::uint64_t all = PhysicalMemory();
  return all > 0 ? all / 2 : kIfUnknown;
}

ImportedFile Read(const PluginList& plugins, const std::filesystem::path& path,
                  LoadProgress& progress, std::uint64_t memory_limit) {
  // Plugins for this extension are asked first. If one is quite sure, no others are.
  constexpr int kQuiteSure = 50;
  const std::string extension = ExtensionOf(path);
  std::vector<std::pair<const PluginInfo*, int>> tries;
  for (const PluginInfo& plugin : plugins.plugins()) {
    if (plugin.Reads(extension)) {
      tries.emplace_back(&plugin, kQuiteSure);
    }
  }
  const std::size_t for_extension = tries.size();
  for (const PluginInfo& plugin : plugins.plugins()) {
    if (!plugin.Reads(extension)) {
      tries.emplace_back(&plugin, kQuiteSure);
    }
  }
  // Then those for the extension once more, even if they aren't sure.
  for (std::size_t i = 0; i < for_extension; ++i) {
    tries.emplace_back(tries[i].first, 1);
  }
  for (const auto& [plugin, lowest_score] : tries) {
    Worker worker(plugins.worker(), *plugin, progress);
    worker.Start(std::array{ToUtf8(plugin->library), ToUtf8(path), extension,
                            std::to_string(lowest_score), std::to_string(memory_limit)});
    if (auto result = Import(worker, progress, ToUtf8(path.stem()), memory_limit).Run()) {
      return *std::move(result);
    }
  }
  throw ImportFailure(Kind::kUnknownFormat);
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
  } catch (const ImportFailure& failure) {
    return failure.error();
  } catch (const std::bad_alloc&) {
    return LoadError{Kind::kOutOfMemory, {}};
  } catch (const std::exception&) {
    return LoadError{Kind::kDamaged, {}};
  }
}

Scene PlaceImported(const ImportedFile& file, double millimeters_per_unit) {
  Scene scene = file.scene;
  if (millimeters_per_unit != 1 && !Scale(scene, millimeters_per_unit)) {
    scene = file.scene;
  }
  const Bounds bounds = BoundsOf(scene);
  const Vec3d middle = bounds.center();
  const Matrix4 move =
      Matrix4::Translation({scene.plate_width_mm / 2 - middle.x,
                            scene.plate_depth_mm / 2 - middle.y, -bounds.minimum.z});
  for (Object& object : scene.objects) {
    for (Instance& instance : object.instances) {
      instance.transform = move * instance.transform;
    }
  }
  return scene;
}

}  // namespace mulciber
