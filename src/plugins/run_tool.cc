#include "plugins/run_tool.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <new>
#include <span>
#include <tuple>
#include <unordered_map>
#include <utility>

#include "core/document/coloring.h"
#include "core/document/object_operation.h"
#include "core/geometry/surface_finder.h"
#include "core/geometry/triangle_source.h"
#include "mulciber_plugin.h"
#include "plugins/part_message.h"
#include "plugins/worker_process.h"
#include "plugins/worker_protocol.h"

namespace mulciber {
namespace {

using Kind = LoadError::Kind;
using Setting = PluginInfo::Setting;

// Of the progress. The rest is for carrying colors over.
constexpr double kSending = 0.1;
constexpr double kRunning = 0.8;

SettingKind KindOf(const Setting& setting) {
  switch (setting.kind) {
    case Setting::Kind::kNumber:
      return setting.is_whole ? SettingKind::kWhole : SettingKind::kNumber;
    case Setting::Kind::kSwitch:
      return SettingKind::kSwitch;
    case Setting::Kind::kColor:
      return SettingKind::kColor;
    case Setting::Kind::kFilament:
      return SettingKind::kFilament;
    case Setting::Kind::kChoice:
    case Setting::Kind::kText:
      break;
  }
  return SettingKind::kText;
}

struct PlaceHash {
  std::size_t operator()(const Vec3f& p) const {
    // Adding 0 makes -0 the same as 0, since they are equal.
    constexpr std::size_t kFactor = 1'000'003;
    std::size_t result = std::bit_cast<std::uint32_t>(p.x + 0.0F);
    result = result * kFactor ^ std::bit_cast<std::uint32_t>(p.y + 0.0F);
    return result * kFactor ^ std::bit_cast<std::uint32_t>(p.z + 0.0F);
  }
};

struct TriangleHash {
  std::size_t operator()(const Triangle& t) const {
    constexpr std::size_t kFactor = 1'000'003;
    return ((std::size_t{t[0]} * kFactor) ^ t[1]) * kFactor ^ t[2];
  }
};

// The same triangle, starting at its lowest corner, and where it started before.
std::pair<Triangle, std::size_t> Turned(const Triangle& t) {
  const auto first = static_cast<std::size_t>(std::ranges::min_element(t) - t.begin());
  return {{t.at(first), t.at((first + 1) % 3), t.at((first + 2) % 3)}, first};
}

// Finds out what of a part is still there after a tool worked on it.
class Comparison {
 public:
  Comparison(const Mesh& before, std::span<const Vec3f> sent) : before_(before) {
    places_.reserve(sent.size());
    for (std::uint32_t i = 0; i < sent.size(); ++i) {
      places_.emplace(sent[i], i);
    }
    const std::span<const Triangle> triangles = before.triangles();
    triangles_.reserve(triangles.size());
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      Triangle joined{};
      for (std::size_t k = 0; k < 3; ++k) {
        joined.at(k) = places_.at(sent[triangles[i].at(k)]);
      }
      const auto [turned, first] = Turned(joined);
      triangles_.try_emplace(turned, Known{i, first});
    }
  }

  // The old vertex at this place of the world, or kNew.
  std::uint32_t VertexAt(const Vec3f& place) const {
    const auto found = places_.find(place);
    return found != places_.end() ? found->second : TriangleSource::kNew;
  }

  // Where each triangle comes from. `places` are in the world, and `mesh` has the same vertices in
  // the part.
  std::vector<TriangleSource> Sources(const Mesh& mesh, std::span<const Vec3f> places,
                                      SolidProgress& progress) const {
    const SurfaceFinder old(before_);
    const double tiny = 1e-5 * Length(before_.bounds().size());
    std::vector<TriangleSource> result;
    result.reserve(mesh.triangles().size());
    for (const Triangle& t : mesh.triangles()) {
      constexpr std::size_t kCheck = 1024;
      if (result.size() % kCheck == 0 && progress.is_canceled()) {
        throw PluginFailure(Kind::kCanceled);
      }
      const Triangle joined = {VertexAt(places[t[0]]), VertexAt(places[t[1]]),
                               VertexAt(places[t[2]])};
      const auto [turned, first] = Turned(joined);
      if (const auto known = triangles_.find(turned); known != triangles_.end()) {
        result.push_back({known->second.triangle, first != known->second.first});
      } else {
        result.push_back(NearestTo(mesh, t, old, tiny));
      }
    }
    return result;
  }

 private:
  struct Known {
    std::uint32_t triangle = 0;
    std::size_t first = 0;
  };

  static Vec3d NormalOf(const std::array<Vec3d, 3>& corners) {
    return Cross(corners[1] - corners[0], corners[2] - corners[0]);
  }

  // The old triangle that this one took the place of, if there is one. The walls of a new hole have
  // none: they stand across the surface, or look the other way.
  static TriangleSource NearestTo(const Mesh& mesh, const Triangle& t, const SurfaceFinder& old,
                                  double tiny) {
    const std::array<Vec3d, 3> corners = {ToDouble(mesh.vertices()[t[0]]),
                                          ToDouble(mesh.vertices()[t[1]]),
                                          ToDouble(mesh.vertices()[t[2]])};
    const Vec3d middle = (corners[0] + corners[1] + corners[2]) * (1.0 / 3);
    const NearestPlace nearest = old.NearestTo(middle);
    const Vec3d own = NormalOf(corners);
    const Vec3d other = NormalOf(old.facets()[nearest.facet]);
    constexpr double kAcross = 0.1;  // The cosine of the angle between them.
    if (nearest.distance > tiny && Dot(own, other) < kAcross * Length(own) * Length(other)) {
      return {};
    }
    return {nearest.facet, true};
  }

  const Mesh& before_;
  std::unordered_map<Vec3f, std::uint32_t, PlaceHash> places_;
  std::unordered_map<Triangle, Known, TriangleHash> triangles_;
};

class ToolRun {
 public:
  ToolRun(WorkerProcess& worker, const Scene& scene, const ToolRequest& request,
          const PluginInfo::Tool& tool, std::uint64_t memory_limit, SolidProgress& progress)
      : worker_(worker),
        scene_(scene),
        request_(request),
        tool_(tool),
        memory_limit_(memory_limit),
        progress_(progress) {}

  void Send() {
    for (const Color& filament : scene_.filaments) {
      worker_.Send(MessageType::kFilament, {std::as_bytes(std::span(&filament, 1))});
    }
    for (std::size_t i = 0; i < request_.objects.size(); ++i) {
      SendObject(request_.objects[i]);
      progress_.SetFraction(kSending * static_cast<double>(i + 1) /
                            static_cast<double>(request_.objects.size()));
    }
    worker_.Send(MessageType::kDone, {});
  }

  ToolResult Receive() {
    while (true) {
      const auto header = worker_.ReadItem<MessageHeader>();
      // About what an object or part takes besides its contents.
      constexpr std::uint64_t kLengthOfOverhead = 1024;
      if (header.type != MessageType::kProgress) {
        received_ += kLengthOfOverhead;
      }
      if (header.length > memory_limit_ || received_ + header.length > memory_limit_) {
        throw PluginFailure(Kind::kOutOfMemory);
      }
      received_ += header.length;
      switch (header.type) {
        case MessageType::kObject:
          ReadObject(header.length);
          break;
        case MessageType::kCopy:
          ReadCopy(header.length);
          break;
        case MessageType::kPart:
          ReadNewPart(header.length);
          break;
        case MessageType::kReplace: {
          PartMessage message = ReadPartMessage(worker_, header.length);
          ExpectFromPlugin(message.header.replaces < sent_.size());
          SentPart& sent = sent_[message.header.replaces];
          sent.is_removed = false;
          sent.replacement = std::move(message);
          break;
        }
        case MessageType::kRemove: {
          ExpectFromPlugin(header.length == sizeof(std::uint64_t));
          const auto number = worker_.ReadItem<std::uint64_t>();
          ExpectFromPlugin(number < sent_.size());
          sent_[static_cast<std::size_t>(number)].is_removed = true;
          break;
        }
        case MessageType::kProgress:
          ExpectFromPlugin(header.length == sizeof(double));
          if (const auto fraction = worker_.ReadItem<double>(); std::isfinite(fraction)) {
            progress_.SetFraction(kSending + kRunning * std::clamp(fraction, 0.0, 1.0));
          }
          break;
        case MessageType::kWarning: {
          constexpr std::size_t kMaxWarnings = 20;
          std::string text = worker_.ReadShortText(header.length);
          if (result_.warnings.size() < kMaxWarnings) {
            result_.warnings.push_back(std::move(text));
          }
          break;
        }
        case MessageType::kDone:
          worker_.ReadEnd(header.length);
          return Finish();
        default:
          ExpectFromPlugin(false);
      }
    }
  }

 private:
  struct SentPart {
    std::size_t object = 0;  // In `places_`.
    std::size_t part = 0;    // In the object.
    bool is_removed = false;
    std::optional<PartMessage> replacement;
  };
  // An object that was selected.
  struct Place {
    std::size_t object = 0;  // In the scene.
    Matrix4 to_world;
    Matrix4 from_world;
    std::vector<Part> added = {};
  };

  void SendObject(const InstanceId& copy) {
    const auto found = std::ranges::find(scene_.objects, copy.object, &Object::id);
    if (found == scene_.objects.end() || copy.index >= found->instances.size()) {
      throw PluginFailure(Kind::kImportFailed);
    }
    const Object& object = *found;
    const Matrix4 to_world = scene_.WorldTransform(object.instances[copy.index]);
    const std::optional<Matrix4> from_world = to_world.Inverse();
    if (!from_world) {
      throw PluginFailure(Kind::kImportFailed);
    }
    const std::size_t number = places_.size();
    places_.push_back({.object = static_cast<std::size_t>(found - scene_.objects.begin()),
                       .to_world = to_world,
                       .from_world = *from_world});
    worker_.Send(MessageType::kObject, {std::as_bytes(std::span(object.name))});
    for (std::size_t i = 0; i < object.parts.size(); ++i) {
      const Part& part = object.parts[i];
      const bool is_selected = !request_.part || *request_.part == i;
      const bool has_filament = part.filament && *part.filament < scene_.filaments.size();
      SendPart(worker_, part, to_world * part.transform, scene_.filaments,
               {.object = static_cast<std::uint32_t>(number),
                .role = static_cast<std::uint8_t>(part.role),
                .is_selected = is_selected ? std::uint8_t{1} : std::uint8_t{0},
                .filament = has_filament ? static_cast<std::uint32_t>(*part.filament + 1) : 0U});
      sent_.push_back({.object = number, .part = i, .is_removed = false, .replacement = {}});
    }
  }

  void ReadObject(std::uint64_t length) {
    ExpectFromPlugin(new_objects_.size() < kMaxNewObjects);
    Object object;
    object.name = worker_.ReadShortText(length);
    object.instances = {{}};
    new_objects_.push_back(std::move(object));
  }

  void ReadCopy(std::uint64_t length) {
    constexpr std::size_t kMaxCopies = 100'000;
    ExpectFromPlugin(++copy_count_ <= kMaxCopies);
    const CopyMessage message = ReadCopyMessage(worker_, length);
    ExpectFromPlugin(message.object >= places_.size() &&
                     message.object - places_.size() < new_objects_.size() &&
                     message.transform.Inverse().has_value());
    Instance copy;
    copy.transform = message.transform;
    new_objects_[static_cast<std::size_t>(message.object) - places_.size()].instances.push_back(
        copy);
  }

  void CheckFilaments(const PartMessage& message) const {
    ExpectFromPlugin(message.header.filament <= scene_.filaments.size() &&
                     std::ranges::all_of(message.filaments, [this](std::uint32_t filament) {
                       return filament <= scene_.filaments.size();
                     }));
  }

  void ReadNewPart(std::uint64_t length) {
    PartMessage message = ReadPartMessage(worker_, length);
    const PartHeader& header = message.header;
    ExpectFromPlugin(header.object < places_.size() + new_objects_.size() &&
                     header.role <= MULCIBER_ROLE_SUPPORT_ENFORCER);
    CheckFilaments(message);
    Part part;
    part.name = std::move(message.name);
    part.role = static_cast<PartRole>(header.role);
    if (header.filament > 0) {
      part.filament = header.filament - 1;
    }
    if (header.has_color != 0) {
      part.color = Color{header.color[0], header.color[1], header.color[2], header.color[3]};
    }
    const bool is_new_object = header.object >= places_.size();
    if (!is_new_object) {
      const Matrix4& from_world = places_[header.object].from_world;
      for (Vec3f& vertex : message.vertices) {
        vertex = ToFloat(from_world.TransformPoint(ToDouble(vertex)));
      }
      if (Mirrors(from_world)) {
        TurnInsideOut(message);
      }
    }
    part.surface = SurfaceWith(message.corner_colors);
    part.mesh = MakeMesh(std::move(message.vertices), message.triangles);
    if (!part.mesh) {
      return;
    }
    Paint(part, message.filaments);
    (is_new_object ? new_objects_[header.object - places_.size()].parts
                   : places_[header.object].added)
        .push_back(std::move(part));
  }

  static void TurnInsideOut(PartMessage& message) {
    for (Triangle& triangle : message.triangles) {
      std::swap(triangle[1], triangle[2]);
    }
    for (auto& colors : message.corner_colors) {
      std::swap(colors[1], colors[2]);
    }
  }

  // Null if there are no triangles.
  static MeshPtr MakeMesh(std::vector<Vec3f> vertices, std::vector<Triangle> triangles) {
    auto mesh = Mesh::Create(std::move(vertices), std::move(triangles));
    if (const auto* error = std::get_if<MeshError>(&mesh)) {
      ExpectFromPlugin(*error == MeshError::kEmpty);
      return nullptr;
    }
    return std::get<MeshPtr>(std::move(mesh));
  }

  // Gives triangles the filaments that the tool chose for them.
  void Paint(Part& part, std::span<const std::uint32_t> filaments) const {
    std::map<std::uint32_t, std::vector<std::uint32_t>> triangles;
    for (std::uint32_t i = 0; i < filaments.size(); ++i) {
      if (filaments[i] > 0) {
        triangles[filaments[i]].push_back(i);
      }
    }
    if (triangles.empty()) {
      return;
    }
    Scene alone;
    alone.filaments = scene_.filaments;
    Object& object = alone.objects.emplace_back();
    object.instances = {{}};
    object.parts.push_back(part);
    for (const auto& [filament, painted] : triangles) {
      alone = WithTrianglesColored(alone, {}, 0, painted, std::size_t{filament} - 1);
    }
    part = alone.objects.front().parts.front();
  }

  // False if nothing is left of it.
  bool Replace(Part& part, PartMessage& message, const Matrix4& object_to_world) {
    CheckFilaments(message);
    const Matrix4 to_world = object_to_world * part.transform;
    const std::optional<Matrix4> inverse = to_world.Inverse();
    ExpectFromPlugin(inverse.has_value());
    const Matrix4 from_world = inverse.value_or(Matrix4());
    if (Mirrors(to_world)) {
      TurnInsideOut(message);
    }
    const Part before = part;
    const std::vector<Vec3f> sent = MovedVertices(*before.mesh, to_world);
    if (std::ranges::equal(sent, message.vertices) &&
        std::ranges::equal(before.mesh->triangles(), message.triangles)) {
      Paint(part, message.filaments);
      return true;
    }
    const Comparison comparison(*before.mesh, sent);
    std::vector<Vec3f> vertices;
    vertices.reserve(message.vertices.size());
    for (const Vec3f& place : message.vertices) {
      // What didn't move stays exactly where it was.
      const std::uint32_t old = comparison.VertexAt(place);
      vertices.push_back(old != TriangleSource::kNew
                             ? before.mesh->vertices()[old]
                             : ToFloat(from_world.TransformPoint(ToDouble(place))));
    }
    part.mesh = MakeMesh(std::move(vertices), message.triangles);
    if (!part.mesh) {
      return false;
    }
    part.ForgetSettings();
    if (before.surface || before.file_data) {
      CarryOver(part, before, comparison.Sources(*part.mesh, message.vertices, progress_));
    }
    Paint(part, message.filaments);
    return true;
  }

  void ChangeObjects() {
    std::vector<std::vector<bool>> is_gone;
    is_gone.reserve(places_.size());
    for (const Place& place : places_) {
      is_gone.emplace_back(scene_.objects[place.object].parts.size());
    }
    for (SentPart& sent : sent_) {
      const Place& place = places_[sent.object];
      Part& part = result_.scene.objects[place.object].parts[sent.part];
      is_gone[sent.object][sent.part] =
          sent.is_removed ||
          (sent.replacement && !Replace(part, *sent.replacement, place.to_world));
      sent.replacement.reset();
    }
    std::vector<ObjectId> empty;
    for (std::size_t i = 0; i < places_.size(); ++i) {
      Object& object = result_.scene.objects[places_[i].object];
      std::vector<Part> parts;
      for (std::size_t k = 0; k < object.parts.size(); ++k) {
        if (!is_gone[i][k]) {
          parts.push_back(std::move(object.parts[k]));
        }
      }
      for (Part& part : places_[i].added) {
        if (part.name.empty()) {
          part.name = tool_.name;
        }
        parts.push_back(std::move(part));
      }
      object.parts = std::move(parts);
      if (object.parts.empty()) {
        empty.push_back(object.id);
      } else if (object != scene_.objects[places_[i].object]) {
        ++result_.changed;
      }
    }
    result_.removed = empty.size();
    std::erase_if(result_.scene.objects, [&empty](const Object& object) {
      return std::ranges::find(empty, object.id) != empty.end();
    });
  }

  void AddObjects() {
    std::erase_if(new_objects_, [](const Object& object) { return object.parts.empty(); });
    for (Object& object : new_objects_) {
      if (object.name.empty()) {
        object.name = tool_.name;
      }
      for (Part& part : object.parts) {
        if (part.name.empty()) {
          part.name = object.name;
        }
      }
    }
    if (new_objects_.empty()) {
      return;
    }
    auto next = static_cast<std::uint64_t>(request_.first_new_id);
    const auto new_id = [&next] { return ObjectId{next++}; };
    if (places_.empty()) {
      // The tool couldn't know where there is room.
      Model model{.scene = {}, .target = request_.target};
      model.scene.filaments = scene_.filaments;
      model.scene.bed = scene_.bed;
      model.scene.objects = std::move(new_objects_);
      Added added = WithModels(result_.scene, {std::move(model)}, new_id, request_.place);
      result_.scene = std::move(added.scene);
      result_.added = std::move(added.added);
      return;
    }
    for (Object& object : new_objects_) {
      object.id = new_id();
      for (std::size_t i = 0; i < object.instances.size(); ++i) {
        Instance& copy = object.instances[i];
        // Its transform still leads to the world.
        const Vec3d middle = Scene().WorldBounds(object, copy).center();
        copy.plate = NearestPlate(result_.scene, middle);
        copy.transform =
            Matrix4::Translation(result_.scene.PlateOrigin(copy.plate) * -1) * copy.transform;
        result_.added.insert({object.id, i});
      }
      result_.scene.objects.push_back(std::move(object));
    }
  }

  ToolResult Finish() {
    progress_.SetFraction(kSending + kRunning);
    result_.scene = scene_;
    ChangeObjects();
    AddObjects();
    result_.is_changed = result_.changed + result_.removed + result_.added.size() > 0;
    progress_.SetFraction(1);
    return std::move(result_);
  }

  WorkerProcess& worker_;
  const Scene& scene_;
  const ToolRequest& request_;
  const PluginInfo::Tool& tool_;
  std::uint64_t memory_limit_;
  SolidProgress& progress_;
  std::vector<Place> places_;
  std::vector<SentPart> sent_;
  std::vector<Object> new_objects_;
  std::uint64_t received_ = 0;
  std::size_t copy_count_ = 0;
  ToolResult result_;
};

ToolResult Run(const PluginList& plugins, const Scene& scene, const ToolRequest& request,
               SolidProgress& progress) {
  const auto plugin = std::ranges::find(plugins.plugins(), request.plugin, &PluginInfo::id);
  if (plugin == plugins.plugins().end()) {
    throw PluginFailure(Kind::kUnknownFormat);
  }
  const auto tool = std::ranges::find(plugin->tools, request.tool, &PluginInfo::Tool::id);
  if (tool == plugin->tools.end()) {
    throw PluginFailure(Kind::kUnknownFormat);
  }
  const std::uint64_t memory_limit =
      request.memory_limit > 0 ? request.memory_limit : DefaultMemoryLimit();
  std::vector<std::string> fields = {"tool", ToUtf8(plugin->entry),       tool->id, std::string(),
                                     "0",    std::to_string(memory_limit)};
  for (const Setting& setting : tool->settings) {
    const auto value = request.values.find(setting.id);
    std::string text =
        value != request.values.end() ? CorrectedValue(setting, value->second) : setting.initial;
    if (setting.kind == Setting::Kind::kFilament && scene.filaments.empty()) {
      text = "0";
    }
    fields.push_back(setting.id);
    fields.emplace_back(1, static_cast<char>(KindOf(setting)));
    fields.push_back(std::move(text));
  }
  WorkerProcess worker(plugins, *plugin, [&progress] { return progress.is_canceled(); });
  worker.Start(fields);
  ToolRun run(worker, scene, request, *tool, memory_limit, progress);
  run.Send();
  return run.Receive();
}

}  // namespace

std::variant<ToolResult, LoadError> RunTool(const PluginList& plugins, const Scene& scene,
                                            const ToolRequest& request, SolidProgress& progress) {
  try {
    return Run(plugins, scene, request, progress);
  } catch (const PluginFailure& failure) {
    return failure.error();
  } catch (const std::bad_alloc&) {
    return LoadError{Kind::kOutOfMemory, {}};
  } catch (const std::exception&) {
    return LoadError{Kind::kDamaged, {}};
  }
}

}  // namespace mulciber
