#include "plugins/export_file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <map>
#include <memory>
#include <new>
#include <span>
#include <utility>

#include "core/io/project_writer.h"
#include "core/io/replacement_file.h"
#include "core/view/colored_surface.h"
#include "plugins/worker_process.h"

namespace mulciber {
namespace {

using Kind = ExportError::Kind;

// Thrown and caught only in this file, for what isn't about the plugin.
class ExportFailure : public std::exception {
 public:
  explicit ExportFailure(Kind kind) : kind_(kind) {}
  const char* what() const noexcept override { return "export failed"; }
  Kind kind() const { return kind_; }

 private:
  Kind kind_;
};

Kind ToExportKind(LoadError::Kind kind) {
  switch (kind) {
    case LoadError::Kind::kOutOfMemory:
      return Kind::kOutOfMemory;
    case LoadError::Kind::kCanceled:
      return Kind::kCanceled;
    case LoadError::Kind::kNoWorker:
      return Kind::kNoWorker;
    case LoadError::Kind::kBadPlugin:
      return Kind::kBadPlugin;
    case LoadError::Kind::kPluginCrashed:
      return Kind::kPluginCrashed;
    default:
      return Kind::kFailed;
  }
}

bool IsWanted(const Selection& selection, const Object& object, std::size_t instance) {
  return selection.empty() || selection.contains({object.id, instance});
}

// A file that is being written.
class Output {
 public:
  explicit Output(const std::filesystem::path& destination)
      : file_(destination), stream_(file_.path(), std::ios::binary) {}

  void Write(std::span<const char> bytes) {
    stream_.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!stream_) {
      throw ExportFailure(Kind::kCannotWrite);
    }
  }

  void Close() {
    stream_.close();
    if (!stream_) {
      throw ExportFailure(Kind::kCannotWrite);
    }
  }
  void Commit() {
    if (!file_.Commit()) {
      throw ExportFailure(Kind::kCannotWrite);
    }
  }

 private:
  ReplacementFile file_;  // Before the stream, so that it is destroyed after it.
  std::ofstream stream_;
};

// Sends the objects to the worker. Each copy becomes an object of its own.
class Sender {
 public:
  Sender(WorkerProcess& worker, const Scene& scene, const Selection& selection,
         LoadProgress& progress)
      : worker_(worker), scene_(scene), selection_(selection), progress_(progress) {}

  // `share` is the part of the whole progress that this makes.
  void Run(double share, ExportReport& report) {
    std::size_t total = 0;
    ForEachCopy([&total](const Object&, const Instance&) { ++total; });
    if (total == 0) {
      throw ExportFailure(Kind::kNothingToExport);
    }
    std::uint32_t number = 0;
    ForEachCopy([&](const Object& object, const Instance& instance) {
      worker_.Send(MessageType::kObject, {std::as_bytes(std::span(object.name))});
      for (const Part& part : object.parts) {
        SendPart(part, scene_.WorldTransform(instance) * part.transform, number, report);
      }
      ++number;
      progress_.fraction = share * number / static_cast<double>(total);
    });
    worker_.Send(MessageType::kDone, {});
  }

 private:
  template <typename Visit>
  void ForEachCopy(const Visit& visit) {
    for (const Object& object : scene_.objects) {
      for (std::size_t i = 0; i < object.instances.size(); ++i) {
        if (IsWanted(selection_, object, i)) {
          visit(object, object.instances[i]);
        }
      }
    }
  }

  void SendPart(const Part& part, const Matrix4& to_world, std::uint32_t object,
                ExportReport& report) {
    const Mesh& mesh = *part.mesh;
    vertices_.clear();
    for (const Vec3f& vertex : mesh.vertices()) {
      const Vec3f moved = ToFloat(to_world.TransformPoint(ToDouble(vertex)));
      if (!std::isfinite(moved.x) || !std::isfinite(moved.y) || !std::isfinite(moved.z)) {
        throw ExportFailure(Kind::kFailed);
      }
      vertices_.push_back(moved);
    }
    const bool has_colors = part.surface && !part.surface->empty();
    CornerColors colors;
    if (has_colors) {
      // Whatever has no color of its own gets that of the part.
      colors = MakeCornerColors(mesh, *part.surface, scene_.filaments, Color{0, 0, 0, 0});
      report.has_approximate_paint = report.has_approximate_paint || colors.is_approximate;
    }
    triangles_.assign(mesh.triangles().begin(), mesh.triangles().end());
    // Mirroring turns a mesh inside out, unless the order of its corners changes too.
    if (Dot(Cross(to_world.TransformVector({1, 0, 0}), to_world.TransformVector({0, 1, 0})),
            to_world.TransformVector({0, 0, 1})) < 0) {
      for (std::size_t i = 0; i < triangles_.size(); ++i) {
        std::swap(triangles_[i][1], triangles_[i][2]);
        if (has_colors) {
          std::swap(colors.triangles[i][1], colors.triangles[i][2]);
        }
      }
    }
    PartHeader header{.object = object,
                      .has_color = part.color ? std::uint8_t{1} : std::uint8_t{0},
                      .has_corner_colors = has_colors ? std::uint8_t{1} : std::uint8_t{0},
                      .name_length = static_cast<std::uint32_t>(part.name.size()),
                      .vertex_count = vertices_.size(),
                      .triangle_count = triangles_.size()};
    if (part.color) {
      header.color = {part.color->red, part.color->green, part.color->blue, part.color->alpha};
    }
    static_assert(sizeof(Color) == 4 && sizeof(Vec3f) == 12 && sizeof(Triangle) == 12);
    worker_.Send(
        MessageType::kPart,
        {std::as_bytes(std::span(&header, 1)), std::as_bytes(std::span(part.name)),
         std::as_bytes(std::span(vertices_)), std::as_bytes(std::span(triangles_)),
         has_colors ? std::as_bytes(std::span(colors.triangles)) : std::span<const std::byte>()});
  }

  WorkerProcess& worker_;
  const Scene& scene_;
  const Selection& selection_;
  LoadProgress& progress_;
  std::vector<Vec3f> vertices_;
  std::vector<Triangle> triangles_;
};

std::filesystem::path CompanionPath(const std::filesystem::path& destination,
                                    const std::string& extension) {
  std::filesystem::path path = destination;
  return path.replace_extension("." + extension);
}

// Reads what the plugin writes, until the end.
class Receiver {
 public:
  Receiver(WorkerProcess& worker, LoadProgress& progress, const PluginInfo::Format& format,
           const std::filesystem::path& destination)
      : worker_(worker),
        progress_(progress),
        format_(format),
        destination_(destination),
        output_(destination) {}

  // `start` is how much of the whole progress was made before.
  void Run(double start, ExportReport& report) {
    while (true) {
      const auto header = worker_.ReadItem<MessageHeader>();
      switch (header.type) {
        case MessageType::kWrite:
          Copy(header.length, output_);
          break;
        case MessageType::kCompanion:
          ReadCompanion(header.length);
          break;
        case MessageType::kProgress:
          Expect(header.length == sizeof(double));
          if (const auto fraction = worker_.ReadItem<double>(); std::isfinite(fraction)) {
            progress_.fraction = start + (1 - start) * std::clamp(fraction, 0.0, 1.0);
          }
          break;
        case MessageType::kWarning: {
          constexpr std::size_t kMaxWarnings = 20;
          std::string text = worker_.ReadShortText(header.length);
          if (report.warnings.size() < kMaxWarnings) {
            report.warnings.push_back(std::move(text));
          }
          break;
        }
        case MessageType::kDone:
          worker_.ReadEnd(header.length);
          Commit();
          return;
        default:
          Expect(false);
      }
    }
  }

 private:
  static void Expect(bool condition) {
    if (!condition) {
      throw PluginFailure(LoadError::Kind::kDamaged);
    }
  }

  void Copy(std::uint64_t length, Output& output) {
    constexpr std::uint64_t kStep = 1 << 20;
    while (length > 0) {
      buffer_.resize(static_cast<std::size_t>(std::min(kStep, length)));
      worker_.Read(std::as_writable_bytes(std::span(buffer_)));
      output.Write(buffer_);
      length -= buffer_.size();
    }
  }

  void ReadCompanion(std::uint64_t length) {
    std::string extension;
    for (char c = worker_.ReadItem<char>(); c != '\0'; c = worker_.ReadItem<char>()) {
      extension.push_back(c);
      Expect(extension.size() < length);
    }
    // Any other could replace a file that the user wasn't asked about.
    Expect(std::ranges::find(format_.companions, extension) != format_.companions.end());
    auto& companion = companions_[extension];
    if (!companion) {
      companion = std::make_unique<Output>(CompanionPath(destination_, extension));
    }
    Copy(length - extension.size() - 1, *companion);
  }

  void Commit() {
    output_.Close();
    for (const auto& [extension, companion] : companions_) {
      companion->Close();
    }
    for (const auto& [extension, companion] : companions_) {
      companion->Commit();
    }
    output_.Commit();
    progress_.fraction = 1;
  }

  WorkerProcess& worker_;
  LoadProgress& progress_;
  const PluginInfo::Format& format_;
  const std::filesystem::path& destination_;
  Output output_;
  std::map<std::string, std::unique_ptr<Output>> companions_;
  std::vector<char> buffer_;
};

const PluginInfo* FindExporter(const PluginList& plugins, const std::string& extension) {
  const auto found =
      std::ranges::find_if(plugins.plugins(), [&extension](const PluginInfo& plugin) {
        return plugin.FormatToWrite(extension) != nullptr;
      });
  return found != plugins.plugins().end() ? &*found : nullptr;
}

ExportReport Export(const PluginList& plugins, const Scene& scene, const Selection& selection,
                    const std::filesystem::path& destination, LoadProgress& progress) {
  const std::string extension = ExtensionOf(destination);
  const PluginInfo* const plugin = FindExporter(plugins, extension);
  if (plugin == nullptr) {
    throw ExportFailure(Kind::kUnknownFormat);
  }
  ExportReport report;
  const Scene printed = ForPlainFile(scene);
  for (std::size_t i = 0; i < scene.objects.size(); ++i) {
    const Object& object = scene.objects[i];
    bool is_wanted = false;
    for (std::size_t j = 0; j < object.instances.size(); ++j) {
      is_wanted = is_wanted || IsWanted(selection, object, j);
    }
    if (is_wanted && printed.objects[i].parts.size() != object.parts.size()) {
      report.left_out_parts = true;
    }
  }
  WorkerProcess worker(plugins.worker(), *plugin, progress);
  worker.Start(std::array{std::string("export"), ToUtf8(plugin->library),
                          ToUtf8(destination.stem()), extension, std::string("0"),
                          std::to_string(DefaultMemoryLimit())});
  constexpr double kSending = 0.3;
  Sender(worker, printed, selection, progress).Run(kSending, report);
  Receiver(worker, progress, *plugin->FormatToWrite(extension), destination).Run(kSending, report);
  return report;
}

}  // namespace

std::variant<ExportReport, ExportError> ExportFile(const PluginList& plugins, const Scene& scene,
                                                   const Selection& selection,
                                                   const std::filesystem::path& destination,
                                                   LoadProgress& progress) {
  try {
    return Export(plugins, scene, selection, destination, progress);
  } catch (const ExportFailure& failure) {
    return ExportError{failure.kind(), {}};
  } catch (const PluginFailure& failure) {
    return ExportError{ToExportKind(failure.error().kind), failure.error().detail};
  } catch (const std::bad_alloc&) {
    return ExportError{Kind::kOutOfMemory, {}};
  } catch (const std::exception&) {
    return ExportError{Kind::kCannotWrite, {}};
  }
}

std::vector<std::filesystem::path> CompanionsOf(const PluginList& plugins,
                                                const std::filesystem::path& destination) {
  std::vector<std::filesystem::path> result;
  const std::string extension = ExtensionOf(destination);
  if (const PluginInfo* const plugin = FindExporter(plugins, extension)) {
    for (const std::string& companion : plugin->FormatToWrite(extension)->companions) {
      result.push_back(CompanionPath(destination, companion));
    }
  }
  return result;
}

bool HasColors(const Scene& scene, const Selection& selection) {
  return std::ranges::any_of(scene.objects, [&](const Object& object) {
    bool is_wanted = false;
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      is_wanted = is_wanted || IsWanted(selection, object, i);
    }
    return is_wanted && std::ranges::any_of(object.parts, [&](const Part& part) {
             return scene.PartColor(part).has_value() || (part.surface && !part.surface->empty());
           });
  });
}

}  // namespace mulciber
