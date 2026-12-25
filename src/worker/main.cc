// Runs one import of one plugin, so that an error in it ends only this program. See
// plugins/worker_protocol.h.
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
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
#include <thread>
#include <utility>
#include <vector>

#include "mulciber_plugin.h"
#include "platform/process.h"
#include "platform/shared_library.h"
#include "plugins/worker_protocol.h"

// Everything about the import that is running.
struct MulciberJob {
  std::ifstream file;
  std::filesystem::path path;
  std::uint64_t size = 0;
  std::string error;
  std::uint32_t object_count = 0;
};

namespace mulciber {
namespace {

std::atomic_bool canceled = false;
std::FILE* output = nullptr;

struct Request {
  std::filesystem::path library;
  std::filesystem::path file;
  std::string extension;
  int lowest_score = 0;
  std::uint64_t memory_limit = 0;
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
  if (fields.size() != 5) {
    return std::nullopt;
  }
  return Request{ToPath(fields[0]), ToPath(fields[1]), std::string(fields[2]),
                 ToNumber<int>(fields[3]), ToNumber<std::uint64_t>(fields[4])};
}

// Ends this program at once, without waiting for other threads or for a plugin.
[[noreturn]] void EndNow(int code) { std::_Exit(code); }

// The app closes our input to cancel. That also happens if the app itself ends.
void WatchInput() {
  constexpr std::chrono::seconds kTimeToStop{2};
  while (std::fgetc(stdin) != EOF) {
  }
  canceled = true;
  std::this_thread::sleep_for(kTimeToStop);
  EndNow(kExitCanceled);
}

void WatchMemory(std::uint64_t limit) {
  constexpr std::chrono::milliseconds kInterval{20};
  while (MemoryInUse() <= limit) {
    std::this_thread::sleep_for(kInterval);
  }
  EndNow(kExitTooMuchMemory);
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
  constexpr std::uintmax_t kMaxSize = 64 << 20;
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

MulciberStatus AddPart(MulciberJob* job, const MulciberPart* part) {
  constexpr std::uint64_t kMaxCount = std::numeric_limits<std::uint32_t>::max();
  const std::string_view name = ToView(part->name);
  if (part->struct_size < sizeof(MulciberPart) || part->object >= job->object_count ||
      part->positions == nullptr || part->triangles == nullptr || part->vertex_count > kMaxCount ||
      part->triangle_count > kMaxCount || name.size() > kMaxCount) {
    return MULCIBER_FAILED;
  }
  const auto vertices = static_cast<std::size_t>(part->vertex_count);
  const auto triangles = static_cast<std::size_t>(part->triangle_count);
  PartHeader header{
      .object = part->object,
      .has_color = part->color != nullptr ? std::uint8_t{1} : std::uint8_t{0},
      .has_corner_colors = part->corner_colors != nullptr ? std::uint8_t{1} : std::uint8_t{0},
      .name_length = static_cast<std::uint32_t>(name.size()),
      .vertex_count = part->vertex_count,
      .triangle_count = part->triangle_count};
  if (part->color != nullptr) {
    std::copy_n(part->color, header.color.size(), header.color.begin());
  }
  Send(MessageType::kPart,
       {BytesOf(header), BytesOf(name), std::as_bytes(std::span(part->positions, vertices * 3)),
        std::as_bytes(std::span(part->triangles, triangles * 3)),
        std::as_bytes(
            std::span(part->corner_colors, part->corner_colors != nullptr ? triangles * 12 : 0))});
  return MULCIBER_OK;
}

std::int32_t ReportProgress(MulciberJob* /*job*/, double fraction) {
  Send(MessageType::kProgress, {BytesOf(fraction)});
  std::fflush(output);
  return canceled ? 1 : 0;
}

void AddWarning(MulciberJob* /*job*/, MulciberString text) {
  Send(MessageType::kWarning, {BytesOf(ToView(text))});
}

void SetError(MulciberJob* job, MulciberString text) { job->error = ToView(text); }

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
                             .set_error = SetError};

// Null if the plugin can't be used.
const MulciberImporter* LoadImporter(const std::filesystem::path& library) {
  const auto init =
      reinterpret_cast<MulciberPluginInit>(LoadFunction(library, "mulciber_plugin_init"));
  const MulciberPlugin* plugin = init != nullptr ? init(&kHost) : nullptr;
  if (plugin == nullptr || plugin->struct_size < sizeof(MulciberPlugin) ||
      plugin->interface_major != MULCIBER_INTERFACE_MAJOR ||
      plugin->interface_minor != MULCIBER_INTERFACE_MINOR || plugin->importer == nullptr ||
      plugin->importer->struct_size < sizeof(MulciberImporter)) {
    return nullptr;
  }
  return plugin->importer;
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

int Run() {
  DisableCrashMessages();
  output = TakeStandardOutput();
  const std::optional<Request> request = ReadRequest();
  if (output == nullptr || !request) {
    std::fputs("mulciber_worker is started by Mulciber, and does nothing by itself.\n", stderr);
    return EXIT_FAILURE;
  }
  std::thread(WatchMemory, request->memory_limit).detach();

  const auto finish = [](MulciberStatus status, std::string_view message) {
    Send(MessageType::kDone, {BytesOf(status), BytesOf(message)});
    std::fflush(output);
    return EXIT_SUCCESS;
  };
  MulciberJob job;
  job.path = request->file;
  job.file.open(job.path, std::ios::binary);
  std::error_code error;
  job.size = std::filesystem::file_size(job.path, error);
  if (!job.file || error) {
    return finish(MULCIBER_CANNOT_READ, {});
  }
  const MulciberImporter* importer = LoadImporter(request->library);
  if (importer == nullptr) {
    return kExitBadPlugin;
  }
  // Not before the library is loaded. On Windows, that can wait forever while another thread reads
  // the input.
  std::thread(WatchInput).detach();
  const int score = Score(*importer, job, request->extension);
  if (score <= 0 || score < request->lowest_score) {
    Send(MessageType::kNotMine, {});
    std::fflush(output);
    return EXIT_SUCCESS;
  }
  const MulciberStatus status = importer->import_file(&job);
  return finish(status, job.error);
}

}  // namespace
}  // namespace mulciber

int main() { mulciber::EndNow(mulciber::Run()); }
