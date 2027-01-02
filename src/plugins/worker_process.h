#ifndef MULCIBER_PLUGINS_WORKER_PROCESS_H_
#define MULCIBER_PLUGINS_WORKER_PROCESS_H_

#include <QProcess>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/io/load_error.h"
#include "plugins/plugin_list.h"
#include "plugins/worker_protocol.h"

namespace mulciber {

// Used only in plugins/, since it can arise deep in reading a message.
class PluginFailure : public std::exception {
 public:
  explicit PluginFailure(LoadError::Kind kind, std::string detail = {})
      : error_{kind, std::move(detail)} {}
  const char* what() const noexcept override { return "a plugin failed"; }
  const LoadError& error() const { return error_; }

 private:
  LoadError error_;
};

std::string ToUtf8(const std::filesystem::path& path);
// In lower case and without the dot.
std::string ExtensionOf(const std::filesystem::path& path);
// Half of the computer's memory.
std::uint64_t DefaultMemoryLimit();

// A running mulciber_worker. Nothing that comes from it is trusted. Everything can throw a
// PluginFailure.
class WorkerProcess {
 public:
  // `plugin` is one of `plugins`. `is_canceled` is asked now and then.
  WorkerProcess(const PluginList& plugins, const PluginInfo& plugin,
                std::function<bool()> is_canceled);
  WorkerProcess(const WorkerProcess&) = delete;
  WorkerProcess& operator=(const WorkerProcess&) = delete;
  ~WorkerProcess() { Stop(); }

  // `fields` are those of the request.
  void Start(std::span<const std::string> fields);
  void Send(MessageType type, std::initializer_list<std::span<const std::byte>> pieces);
  void Read(std::span<std::byte> bytes);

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
  // For showing. Control characters, which could change how a list looks, become spaces.
  std::string ReadShortText(std::uint64_t length);
  // Reads the contents of kDone. Throws if it says that something went wrong.
  void ReadEnd(std::uint64_t length);

 private:
  void Write(std::span<const std::byte> bytes);
  [[noreturn]] void ThrowEnd() const;
  // Asks it to stop, and ends it if it doesn't.
  void Stop();

  const PluginList& plugins_;
  const PluginInfo& plugin_;
  std::function<bool()> is_canceled_;
  QProcess process_;
};

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_WORKER_PROCESS_H_
