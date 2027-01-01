// Runs one import, export or tool of one plugin, so that an error in it ends only this program. See
// plugins/worker_protocol.h.
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mulciber_plugin.h"
#include "platform/process.h"
#include "platform/shared_library.h"
#include "plugins/worker_protocol.h"
#include "worker/watch.h"

// One part that the plugin gets, as the app sent it.
struct ReceivedPart {
  mulciber::PartHeader header;
  std::string name;
  std::vector<float> positions;
  std::vector<std::uint32_t> triangles;
  std::vector<std::uint8_t> corner_colors;
};

// A value that the user chose for a tool.
struct ReceivedSetting {
  std::string id;
  char kind = '\0';  // A SettingKind.
  std::string value;
};

// Everything about what is running.
struct MulciberJob {
  std::ifstream file;
  std::filesystem::path path;
  std::uint64_t size = 0;
  std::string error;
  std::uint32_t object_count = 0;
  bool has_geometry = false;  // It has added a part or a copy.

  // Only for an export or a tool.
  std::string file_name;
  std::vector<std::string> objects;
  std::vector<ReceivedPart> parts;

  // Only for a tool.
  std::vector<ReceivedSetting> settings;
  std::vector<std::array<std::uint8_t, 4>> filaments;
};

namespace mulciber {
namespace {

std::FILE* output = nullptr;

enum class Action { kImport, kExport, kTool };

struct Request {
  Action action = Action::kImport;
  std::filesystem::path library;
  std::filesystem::path file;
  std::string extension;
  int lowest_score = 0;
  std::uint64_t memory_limit = 0;
  std::vector<ReceivedSetting> settings;
};

std::filesystem::path ToPath(std::string_view utf8) {
  return {std::u8string(utf8.begin(), utf8.end())};
}

template <typename Number>
Number ToNumber(std::string_view text) {
  Number value{};
  std::from_chars(text.data(), text.data() + text.size(), value);
  return value;
}

std::optional<Request> ReadRequest() {
  constexpr std::uint64_t kMaxLength = 1 << 20;
  std::uint64_t length = 0;
  if (std::fread(&length, sizeof(length), 1, stdin) != 1 || length > kMaxLength) {
    return std::nullopt;
  }
  std::string text(static_cast<std::size_t>(length), '\0');
  if (std::fread(text.data(), 1, text.size(), stdin) != text.size()) {
    return std::nullopt;
  }
  std::vector<std::string_view> fields;
  for (std::string_view rest = text; !rest.empty();) {
    const std::size_t end = rest.find('\0');
    fields.push_back(rest.substr(0, end));
    rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1);
  }
  constexpr std::size_t kFixed = 6;
  constexpr std::size_t kForSetting = 3;
  if (fields.size() < kFixed || (fields.size() - kFixed) % kForSetting != 0) {
    return std::nullopt;
  }
  Request request{.action = fields[0] == "export" ? Action::kExport
                            : fields[0] == "tool" ? Action::kTool
                                                  : Action::kImport,
                  .library = ToPath(fields[1]),
                  .file = ToPath(fields[2]),
                  .extension = std::string(fields[3]),
                  .lowest_score = ToNumber<int>(fields[4]),
                  .memory_limit = ToNumber<std::uint64_t>(fields[5]),
                  .settings = {}};
  for (std::size_t i = kFixed; i < fields.size(); i += kForSetting) {
    request.settings.push_back({.id = std::string(fields[i]),
                                .kind = fields[i + 1].empty() ? '\0' : fields[i + 1].front(),
                                .value = std::string(fields[i + 2])});
  }
  return request;
}

template <typename Item>
bool ReadInput(std::span<Item> items) {
  return items.empty() ||
         std::fread(items.data(), sizeof(Item), items.size(), stdin) == items.size();
}

// What the plugin gets. False if the app is gone.
bool ReadObjects(MulciberJob& job) {
  while (true) {
    MessageHeader header;
    if (!ReadInput(std::span(&header, 1))) {
      return false;
    }
    if (header.type == MessageType::kDone) {
      return true;
    }
    if (header.type == MessageType::kObject) {
      std::string& name = job.objects.emplace_back(static_cast<std::size_t>(header.length), '\0');
      if (!ReadInput(std::span(name))) {
        return false;
      }
      continue;
    }
    if (header.type == MessageType::kFilament) {
      if (!ReadInput(std::span<std::uint8_t>(job.filaments.emplace_back()))) {
        return false;
      }
      continue;
    }
    ReceivedPart& part = job.parts.emplace_back();
    if (!ReadInput(std::span(&part.header, 1))) {
      return false;
    }
    const auto triangles = static_cast<std::size_t>(part.header.triangle_count);
    part.name.resize(part.header.name_length);
    part.positions.resize(static_cast<std::size_t>(part.header.vertex_count) * 3);
    part.triangles.resize(triangles * 3);
    part.corner_colors.resize(part.header.has_corner_colors != 0 ? triangles * 12 : 0);
    if (!ReadInput(std::span(part.name)) || !ReadInput(std::span(part.positions)) ||
        !ReadInput(std::span(part.triangles)) || !ReadInput(std::span(part.corner_colors))) {
      return false;
    }
  }
}

template <typename Item>
std::span<const std::byte> BytesOf(const Item& item) {
  return std::as_bytes(std::span(&item, 1));
}

std::string_view ToView(const MulciberString& text) {
  return text.data != nullptr ? std::string_view(text.data, static_cast<std::size_t>(text.length))
                              : std::string_view();
}

std::span<const std::byte> BytesOf(std::string_view text) {
  return std::as_bytes(std::span(text.data(), text.size()));
}

void Send(MessageType type, std::initializer_list<std::span<const std::byte>> pieces) {
  MessageHeader header{.type = type};
  for (const auto& piece : pieces) {
    header.length += piece.size();
  }
  bool is_written = std::fwrite(&header, sizeof(header), 1, output) == 1;
  for (const auto& piece : pieces) {
    // Even for no bytes, fwrite() may not be given a null pointer.
    if (!piece.empty()) {
      is_written = is_written && std::fwrite(piece.data(), 1, piece.size(), output) == piece.size();
    }
  }
  if (!is_written) {
    EndNow(kExitCanceled);  // The app is gone.
  }
}

// What the plugin can call. None of it throws.

std::uint64_t FileSize(MulciberJob* job) { return job->size; }

std::uint64_t ReadFile(MulciberJob* job, std::uint64_t offset, void* buffer, std::uint64_t length) {
  if (offset >= job->size || buffer == nullptr) {
    return 0;
  }
  job->file.clear();
  job->file.seekg(static_cast<std::streamoff>(offset));
  job->file.read(static_cast<char*>(buffer),
                 static_cast<std::streamsize>(std::min(length, job->size - offset)));
  return static_cast<std::uint64_t>(job->file.gcount());
}

// True if `name` can't lead out of a folder, on any system.
bool StaysInside(std::string_view name) {
  if (name.empty() || name.front() == '/' || name.front() == '\\' ||
      name.find_first_of(std::string_view(":\0", 2)) != std::string_view::npos) {
    return false;
  }
  for (std::size_t start = 0; start <= name.size();) {
    const std::size_t end = std::min(name.find_first_of("/\\", start), name.size());
    if (name.substr(start, end - start) == "..") {
      return false;
    }
    start = end + 1;
  }
  return true;
}

MulciberStatus ReadNeighbor(MulciberJob* job, MulciberString name,
                            void (*receive)(void* context, const void* data, std::uint64_t length),
                            void* context) {
  // The numbers of a glTF file can be as large as a model.
  constexpr std::uintmax_t kMaxSize = std::uintmax_t{1} << 30;
  if (!StaysInside(ToView(name))) {
    return MULCIBER_CANNOT_READ;
  }
  std::string normal(ToView(name));
  std::ranges::replace(normal, '\\', '/');
  const std::filesystem::path path = job->path.parent_path() / ToPath(normal);
  std::error_code error;
  if (!std::filesystem::is_regular_file(path, error) ||
      std::filesystem::file_size(path, error) > kMaxSize || error) {
    return MULCIBER_CANNOT_READ;
  }
  std::ifstream file(path, std::ios::binary);
  const std::string contents((std::istreambuf_iterator(file)), std::istreambuf_iterator<char>());
  if (file.bad() || !file.is_open()) {
    return MULCIBER_CANNOT_READ;
  }
  receive(context, contents.data(), contents.size());
  return MULCIBER_OK;
}

MulciberStatus SetUnit(MulciberJob* /*job*/, double millimeters) {
  Send(MessageType::kUnit, {BytesOf(millimeters)});
  return MULCIBER_OK;
}

MulciberStatus AddObject(MulciberJob* job, MulciberString name, std::uint32_t* number) {
  Send(MessageType::kObject, {BytesOf(ToView(name))});
  *number = job->object_count++;
  return MULCIBER_OK;
}

MulciberStatus SetUp(MulciberJob* job, MulciberUp up) {
  if (job->has_geometry || up < MULCIBER_UP_Z || up > MULCIBER_UP_MINUS_X) {
    return MULCIBER_FAILED;
  }
  Send(MessageType::kUp, {BytesOf(up)});
  return MULCIBER_OK;
}

MulciberStatus AddCopy(MulciberJob* job, std::uint32_t object, const double* transform) {
  constexpr std::size_t kNumbers = 12;
  if (transform == nullptr || object >= job->object_count) {
    return MULCIBER_FAILED;
  }
  job->has_geometry = true;
  Send(MessageType::kCopy,
       {BytesOf(std::uint64_t{object}), std::as_bytes(std::span(transform, kNumbers))});
  return MULCIBER_OK;
}

// Sends a part as a kPart or kReplace message.
MulciberStatus SendPart(MessageType type, const MulciberPart* part, std::uint32_t object,
                        std::uint32_t replaces) {
  constexpr std::uint64_t kMaxCount = std::numeric_limits<std::uint32_t>::max();
  const std::string_view name = ToView(part->name);
  if (part->struct_size < sizeof(MulciberPart) || part->positions == nullptr ||
      part->triangles == nullptr || part->vertex_count > kMaxCount ||
      part->triangle_count > kMaxCount || name.size() > kMaxCount) {
    return MULCIBER_FAILED;
  }
  const auto vertices = static_cast<std::size_t>(part->vertex_count);
  const auto triangles = static_cast<std::size_t>(part->triangle_count);
  PartHeader header{
      .object = object,
      .has_color = part->color != nullptr ? std::uint8_t{1} : std::uint8_t{0},
      .has_corner_colors = part->corner_colors != nullptr ? std::uint8_t{1} : std::uint8_t{0},
      .role = static_cast<std::uint8_t>(part->role),
      .name_length = static_cast<std::uint32_t>(name.size()),
      .vertex_count = part->vertex_count,
      .triangle_count = part->triangle_count,
      .replaces = replaces,
      .filament = part->filament,
      .has_triangle_filaments = part->triangle_filaments != nullptr ? 1U : 0U};
  if (part->color != nullptr) {
    std::copy_n(part->color, header.color.size(), header.color.begin());
  }
  Send(type,
       {BytesOf(header), BytesOf(name), std::as_bytes(std::span(part->positions, vertices * 3)),
        std::as_bytes(std::span(part->triangles, triangles * 3)),
        std::as_bytes(
            std::span(part->corner_colors, part->corner_colors != nullptr ? triangles * 12 : 0)),
        std::as_bytes(std::span(part->triangle_filaments,
                                part->triangle_filaments != nullptr ? triangles : 0))});
  return MULCIBER_OK;
}

MulciberStatus AddPart(MulciberJob* job, const MulciberPart* part) {
  if (part->object >= job->object_count) {
    return MULCIBER_FAILED;
  }
  job->has_geometry = true;
  return SendPart(MessageType::kPart, part, part->object, 0);
}

MulciberStatus ReplacePart(MulciberJob* job, std::uint32_t number, const MulciberPart* part) {
  return number < job->parts.size() ? SendPart(MessageType::kReplace, part, 0, number)
                                    : MULCIBER_FAILED;
}

MulciberStatus RemovePart(MulciberJob* job, std::uint32_t number) {
  if (number >= job->parts.size()) {
    return MULCIBER_FAILED;
  }
  Send(MessageType::kRemove, {BytesOf(std::uint64_t{number})});
  return MULCIBER_OK;
}

std::int32_t ReportProgress(MulciberJob* /*job*/, double fraction) {
  Send(MessageType::kProgress, {BytesOf(fraction)});
  std::fflush(output);
  return IsCanceled() ? 1 : 0;
}

void AddWarning(MulciberJob* /*job*/, MulciberString text) {
  Send(MessageType::kWarning, {BytesOf(ToView(text))});
}

void SetError(MulciberJob* job, MulciberString text) { job->error = ToView(text); }

MulciberString ToPlain(std::string_view text) { return {text.data(), text.size()}; }

MulciberString FileName(MulciberJob* job) { return ToPlain(job->file_name); }

std::uint32_t ObjectCount(MulciberJob* job) {
  return static_cast<std::uint32_t>(job->objects.size());
}

MulciberString ObjectName(MulciberJob* job, std::uint32_t object) {
  return object < job->objects.size() ? ToPlain(job->objects[object]) : MulciberString{};
}

std::uint32_t PartCount(MulciberJob* job) { return static_cast<std::uint32_t>(job->parts.size()); }

MulciberStatus GetPart(MulciberJob* job, std::uint32_t number, MulciberPart* part) {
  if (number >= job->parts.size() || part->struct_size < sizeof(MulciberPart)) {
    return MULCIBER_FAILED;
  }
  const ReceivedPart& received = job->parts[number];
  *part = {
      .struct_size = part->struct_size,
      .object = received.header.object,
      .name = ToPlain(received.name),
      .positions = received.positions.data(),
      .vertex_count = received.header.vertex_count,
      .triangles = received.triangles.data(),
      .triangle_count = received.header.triangle_count,
      .color = received.header.has_color != 0 ? received.header.color.data() : nullptr,
      .corner_colors = received.corner_colors.empty() ? nullptr : received.corner_colors.data(),
      .role = received.header.role,
      .is_selected = received.header.is_selected,
      .filament = received.header.filament,
      .triangle_filaments = nullptr};
  return MULCIBER_OK;
}

std::span<const std::byte> BytesOf(const void* data, std::uint64_t length) {
  return {static_cast<const std::byte*>(data), static_cast<std::size_t>(length)};
}

MulciberStatus WriteFile(MulciberJob* /*job*/, const void* data, std::uint64_t length) {
  Send(MessageType::kWrite, {BytesOf(data, length)});
  return MULCIBER_OK;
}

MulciberStatus WriteCompanion(MulciberJob* /*job*/, MulciberString extension, const void* data,
                              std::uint64_t length) {
  const std::string name(ToView(extension));
  Send(MessageType::kCompanion, {BytesOf(name.c_str(), name.size() + 1), BytesOf(data, length)});
  return MULCIBER_OK;
}

// Null if there is no such setting.
const ReceivedSetting* FindSetting(const MulciberJob& job, const MulciberString& id) {
  const auto found = std::ranges::find(job.settings, ToView(id), &ReceivedSetting::id);
  return found != job.settings.end() ? &*found : nullptr;
}

bool IsText(const ReceivedSetting& setting) {
  const auto kind = static_cast<SettingKind>(setting.kind);
  return kind == SettingKind::kText || kind == SettingKind::kColor;
}

MulciberStatus GetNumber(MulciberJob* job, MulciberString id, double* value) {
  const ReceivedSetting* const setting = FindSetting(*job, id);
  if (setting == nullptr || IsText(*setting)) {
    return MULCIBER_FAILED;
  }
  // Standard C++, unlike from_chars() on older versions of macOS. Nothing here sets a locale.
  *value = std::strtod(setting->value.c_str(), nullptr);
  return MULCIBER_OK;
}

MulciberStatus GetText(MulciberJob* job, MulciberString id, MulciberString* value) {
  const ReceivedSetting* const setting = FindSetting(*job, id);
  if (setting == nullptr || !IsText(*setting)) {
    return MULCIBER_FAILED;
  }
  *value = ToPlain(setting->value);
  return MULCIBER_OK;
}

std::uint32_t FilamentCount(MulciberJob* job) {
  return static_cast<std::uint32_t>(job->filaments.size());
}

MulciberStatus GetFilament(MulciberJob* job, std::uint32_t number, std::uint8_t* color) {
  if (number < 1 || number > job->filaments.size()) {
    return MULCIBER_FAILED;
  }
  std::ranges::copy(job->filaments[number - 1], color);
  return MULCIBER_OK;
}

constexpr MulciberHost kHost{.struct_size = sizeof(MulciberHost),
                             .interface_major = MULCIBER_INTERFACE_MAJOR,
                             .interface_minor = MULCIBER_INTERFACE_MINOR,
                             .file_size = FileSize,
                             .read_file = ReadFile,
                             .read_neighbor = ReadNeighbor,
                             .set_unit = SetUnit,
                             .add_object = AddObject,
                             .add_part = AddPart,
                             .report_progress = ReportProgress,
                             .add_warning = AddWarning,
                             .set_error = SetError,
                             .file_name = FileName,
                             .object_count = ObjectCount,
                             .object_name = ObjectName,
                             .part_count = PartCount,
                             .get_part = GetPart,
                             .write_file = WriteFile,
                             .write_companion = WriteCompanion,
                             .set_up = SetUp,
                             .add_copy = AddCopy,
                             .get_number = GetNumber,
                             .get_text = GetText,
                             .filament_count = FilamentCount,
                             .get_filament = GetFilament,
                             .replace_part = ReplacePart,
                             .remove_part = RemovePart};

// Null if the plugin can't be used.
const MulciberPlugin* LoadPlugin(const std::filesystem::path& library) {
  const auto init =
      reinterpret_cast<MulciberPluginInit>(LoadFunction(library, "mulciber_plugin_init"));
  const MulciberPlugin* plugin = init != nullptr ? init(&kHost) : nullptr;
  if (plugin == nullptr || plugin->struct_size < sizeof(MulciberPlugin) ||
      plugin->interface_major != MULCIBER_INTERFACE_MAJOR ||
      plugin->interface_minor != MULCIBER_INTERFACE_MINOR) {
    return nullptr;
  }
  return plugin;
}

int Score(const MulciberImporter& importer, MulciberJob& job, std::string_view extension) {
  constexpr std::size_t kHeadLength = 64 << 10;
  std::vector<std::uint8_t> head(kHeadLength);
  head.resize(static_cast<std::size_t>(ReadFile(&job, 0, head.data(), head.size())));
  const MulciberProbe probe{.struct_size = sizeof(MulciberProbe),
                            .head_length = static_cast<std::uint32_t>(head.size()),
                            .head = head.data(),
                            .file_size = job.size,
                            .extension = {extension.data(), extension.size()}};
  return importer.probe(&probe);
}

// Whether it has what this is about.
bool CanDo(const MulciberPlugin* plugin, Action action) {
  if (plugin == nullptr) {
    return false;
  }
  switch (action) {
    case Action::kImport:
      return plugin->importer != nullptr &&
             plugin->importer->struct_size >= sizeof(MulciberImporter);
    case Action::kExport:
      return plugin->exporter != nullptr &&
             plugin->exporter->struct_size >= sizeof(MulciberExporter);
    case Action::kTool:
      return plugin->tools != nullptr && plugin->tools->struct_size >= sizeof(MulciberTools);
  }
  return false;
}

int Run() {
  DisableCrashMessages();
  output = TakeStandardOutput();
  std::optional<Request> request = ReadRequest();
  if (output == nullptr || !request) {
    std::fputs("mulciber_worker is started by Mulciber, and does nothing by itself.\n", stderr);
    return EXIT_FAILURE;
  }
  WatchMemory(request->memory_limit);

  const auto finish = [](MulciberStatus status, std::string_view message) {
    Send(MessageType::kDone, {BytesOf(status), BytesOf(message)});
    std::fflush(output);
    return EXIT_SUCCESS;
  };
  MulciberJob job;
  if (request->action != Action::kImport) {
    const std::u8string name = request->file.u8string();
    job.file_name.assign(name.begin(), name.end());
    if (!ReadObjects(job)) {
      return kExitCanceled;
    }
    job.settings = std::move(request->settings);
    job.object_count = static_cast<std::uint32_t>(job.objects.size());
  } else {
    job.path = request->file;
    job.file.open(job.path, std::ios::binary);
    std::error_code error;
    job.size = std::filesystem::file_size(job.path, error);
    if (!job.file || error) {
      return finish(MULCIBER_CANNOT_READ, {});
    }
  }
  const MulciberPlugin* plugin = LoadPlugin(request->library);
  if (!CanDo(plugin, request->action)) {
    return kExitBadPlugin;
  }
  WatchInput();
  if (request->action == Action::kExport) {
    return finish(plugin->exporter->export_file(&job, ToPlain(request->extension)), job.error);
  }
  if (request->action == Action::kTool) {
    return finish(plugin->tools->run_tool(&job, ToPlain(job.file_name)), job.error);
  }
  const int score = Score(*plugin->importer, job, request->extension);
  if (score <= 0 || score < request->lowest_score) {
    Send(MessageType::kNotMine, {});
    std::fflush(output);
    return EXIT_SUCCESS;
  }
  const MulciberStatus status = plugin->importer->import_file(&job);
  return finish(status, job.error);
}

}  // namespace
}  // namespace mulciber

int main() { mulciber::EndNow(mulciber::Run()); }
