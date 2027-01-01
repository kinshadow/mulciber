// An optional C++20 layer over mulciber_plugin.h. It is compiled into the plugin, so it isn't part
// of the interface.
#ifndef MULCIBER_PLUGIN_HPP_
#define MULCIBER_PLUGIN_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "mulciber_plugin.h"

namespace mulciber_sdk {

// Throw it to end what is running. `what()` is shown to the user.
class PluginError : public std::exception {
 public:
  explicit PluginError(MulciberStatus status, std::string message = {})
      : status_(status), message_(std::move(message)) {}
  const char* what() const noexcept override { return message_.c_str(); }
  MulciberStatus status() const { return status_; }

 private:
  MulciberStatus status_;
  std::string message_;
};

inline MulciberString ToString(std::string_view text) { return {text.data(), text.size()}; }
inline std::string_view ToView(const MulciberString& text) {
  return text.data != nullptr ? std::string_view(text.data, static_cast<std::size_t>(text.length))
                              : std::string_view();
}

struct Part {
  std::string_view name;
  std::span<const float> positions;               // 3 for each vertex.
  std::span<const std::uint32_t> triangles;       // 3 for each triangle.
  const std::uint8_t* color = nullptr;            // 4 values, or null.
  std::span<const std::uint8_t> corner_colors{};  // 12 for each triangle, or none.
  // Only for tools. See MulciberPart.
  MulciberRole role = MULCIBER_ROLE_SOLID;
  bool is_selected = false;
  std::uint32_t filament = 0;                           // Counted from 1, or 0 for none.
  std::span<const std::uint32_t> triangle_filaments{};  // One for each triangle, or none.
};

// An import, export or tool, with errors as exceptions.
class Job {
 public:
  Job(const MulciberHost& host, MulciberJob* job) : host_(host), job_(job) {}

  std::uint64_t file_size() const { return host_.file_size(job_); }

  // Returns how much was read. Less than `buffer` has room for only at the end of the file.
  std::size_t Read(std::uint64_t offset, std::span<char> buffer) const {
    return static_cast<std::size_t>(host_.read_file(job_, offset, buffer.data(), buffer.size()));
  }

  // False if it can't be read.
  bool ReadNeighbor(std::string_view name, std::string& contents) const {
    const auto receive = [](void* context, const void* data, std::uint64_t length) {
      static_cast<std::string*>(context)->assign(static_cast<const char*>(data),
                                                 static_cast<std::size_t>(length));
    };
    return host_.read_neighbor(job_, ToString(name), receive, &contents) == MULCIBER_OK;
  }

  void SetUnit(double millimeters) const { Check(host_.set_unit(job_, millimeters)); }

  // Before any part or copy.
  void SetUp(MulciberUp up) const { Check(host_.set_up(job_, up)); }

  std::uint32_t AddObject(std::string_view name) const {
    std::uint32_t number = 0;
    Check(host_.add_object(job_, ToString(name), &number));
    return number;
  }

  void AddPart(std::uint32_t object, const Part& part) const {
    const MulciberPart plain = ToPlain(object, part);
    Check(host_.add_part(job_, &plain));
  }

  // Three rows of four. See MulciberHost::add_copy.
  void AddCopy(std::uint32_t object, const std::array<double, 12>& transform) const {
    Check(host_.add_copy(job_, object, transform.data()));
  }

  // Throws if it was canceled.
  void ReportProgress(double fraction) const {
    if (host_.report_progress(job_, fraction) != 0) {
      throw PluginError(MULCIBER_CANCELED);
    }
  }

  // For exports and tools.
  std::string_view file_name() const { return ToView(host_.file_name(job_)); }
  std::uint32_t object_count() const { return host_.object_count(job_); }
  std::string_view ObjectName(std::uint32_t object) const {
    return ToView(host_.object_name(job_, object));
  }
  std::uint32_t part_count() const { return host_.part_count(job_); }
  // `object` gets the number of its object.
  Part GetPart(std::uint32_t number, std::uint32_t& object) const {
    MulciberPart plain{};
    plain.struct_size = sizeof(MulciberPart);
    Check(host_.get_part(job_, number, &plain));
    object = plain.object;
    const auto vertices = static_cast<std::size_t>(plain.vertex_count);
    const auto triangles = static_cast<std::size_t>(plain.triangle_count);
    return {
        .name = ToView(plain.name),
        .positions = {plain.positions, vertices * 3},
        .triangles = {plain.triangles, triangles * 3},
        .color = plain.color,
        .corner_colors = {plain.corner_colors, plain.corner_colors != nullptr ? triangles * 12 : 0},
        .role = plain.role,
        .is_selected = plain.is_selected != 0,
        .filament = plain.filament,
        .triangle_filaments = {}};
  }
  void Write(std::string_view data) const {
    Check(host_.write_file(job_, data.data(), data.size()));
  }
  void WriteCompanion(std::string_view extension, std::string_view data) const {
    Check(host_.write_companion(job_, ToString(extension), data.data(), data.size()));
  }

  // For tools. A number, a switch as 0 or 1, or a filament.
  double GetNumber(std::string_view setting) const {
    double value = 0;
    Check(host_.get_number(job_, ToString(setting), &value));
    return value;
  }
  // A text, the ID of a choice, or a color such as "#ff8000".
  std::string_view GetText(std::string_view setting) const {
    MulciberString value{};
    Check(host_.get_text(job_, ToString(setting), &value));
    return ToView(value);
  }
  std::uint32_t filament_count() const { return host_.filament_count(job_); }
  // Counted from 1.
  std::array<std::uint8_t, 4> GetFilament(std::uint32_t number) const {
    std::array<std::uint8_t, 4> color{};
    Check(host_.get_filament(job_, number, color.data()));
    return color;
  }
  // Changes the mesh and the painting. See MulciberHost::replace_part.
  void ReplacePart(std::uint32_t number, const Part& part) const {
    const MulciberPart plain = ToPlain(0, part);
    Check(host_.replace_part(job_, number, &plain));
  }
  void RemovePart(std::uint32_t number) const { Check(host_.remove_part(job_, number)); }

  void AddWarning(std::string_view text) const { host_.add_warning(job_, ToString(text)); }

 private:
  static MulciberPart ToPlain(std::uint32_t object, const Part& part) {
    return {.struct_size = sizeof(MulciberPart),
            .object = object,
            .name = ToString(part.name),
            .positions = part.positions.data(),
            .vertex_count = part.positions.size() / 3,
            .triangles = part.triangles.data(),
            .triangle_count = part.triangles.size() / 3,
            .color = part.color,
            .corner_colors = part.corner_colors.empty() ? nullptr : part.corner_colors.data(),
            .role = part.role,
            .is_selected = 0,
            .filament = part.filament,
            .triangle_filaments =
                part.triangle_filaments.empty() ? nullptr : part.triangle_filaments.data()};
  }

  static void Check(MulciberStatus status) {
    if (status != MULCIBER_OK) {
      throw PluginError(status);
    }
  }

  const MulciberHost& host_;
  MulciberJob* job_;
};

// Calls `run` with a Job, and turns exceptions into errors, since none may leave a plugin.
template <typename Run>
MulciberStatus Guard(const MulciberHost& host, MulciberJob* job, const Run& run) noexcept {
  try {
    run(Job(host, job));
    return MULCIBER_OK;
  } catch (const PluginError& error) {
    host.set_error(job, ToString(error.what()));
    return error.status();
  } catch (const std::bad_alloc&) {
    return MULCIBER_OUT_OF_MEMORY;
  } catch (const std::exception& error) {
    host.set_error(job, ToString(error.what()));
    return MULCIBER_FAILED;
  }
}

}  // namespace mulciber_sdk

#endif  // MULCIBER_PLUGIN_HPP_
