#include "plugins/worker_process.h"

#include <QByteArray>
#include <QString>
#include <utility>

#include "mulciber_plugin.h"
#include "platform/process.h"

namespace mulciber {
namespace {

using Kind = LoadError::Kind;

QString ToText(const std::filesystem::path& path) {
  return QString::fromStdU16String(path.u16string());
}

}  // namespace

std::string ToUtf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return {text.begin(), text.end()};
}

std::string ExtensionOf(const std::filesystem::path& path) {
  const QString extension = QString::fromStdU16String(path.extension().u16string());
  return extension.mid(1).toLower().toStdString();
}

std::uint64_t DefaultMemoryLimit() {
  constexpr std::uint64_t kIfUnknown = std::uint64_t{4} << 30;
  const std::uint64_t all = PhysicalMemory();
  return all > 0 ? all / 2 : kIfUnknown;
}

WorkerProcess::WorkerProcess(const PluginList& plugins, const PluginInfo& plugin,
                             std::function<bool()> is_canceled)
    : plugins_(plugins), plugin_(plugin), is_canceled_(std::move(is_canceled)) {
  if (plugin.kind == PluginInfo::Kind::kPython) {
    process_.setProgram(ToText(plugins.python()));
    // Ignores the user's own Python and its settings, and writes nothing beside the plugin.
    process_.setArguments({"-I", "-B", "-X", "utf8", "-m", "mulciber._worker"});
  } else {
    process_.setProgram(ToText(plugins.worker()));
  }
}

void WorkerProcess::Start(std::span<const std::string> fields) {
  process_.start();
  if (!process_.waitForStarted()) {
    throw PluginFailure(Kind::kNoWorker);
  }
  QByteArray text;
  for (const std::string& field : fields) {
    text.append(field.data(), static_cast<qsizetype>(field.size())).append('\0');
  }
  const auto length = static_cast<std::uint64_t>(text.size());
  process_.write(reinterpret_cast<const char*>(&length), sizeof(length));
  process_.write(text);
}

void WorkerProcess::Send(MessageType type,
                         std::initializer_list<std::span<const std::byte>> pieces) {
  MessageHeader header{.type = type};
  for (const auto& piece : pieces) {
    header.length += piece.size();
  }
  Write(std::as_bytes(std::span(&header, 1)));
  for (const auto& piece : pieces) {
    Write(piece);
  }
}

void WorkerProcess::Write(std::span<const std::byte> bytes) {
  // QProcess keeps what the worker hasn't taken yet, so don't give it much at once.
  constexpr std::size_t kStep = 4 << 20;
  constexpr int kWaitMs = 50;
  while (!bytes.empty()) {
    const auto step = bytes.first(std::min(kStep, bytes.size()));
    process_.write(reinterpret_cast<const char*>(step.data()), static_cast<qint64>(step.size()));
    bytes = bytes.subspan(step.size());
    while (process_.bytesToWrite() > static_cast<qint64>(kStep)) {
      if (is_canceled_()) {
        throw PluginFailure(Kind::kCanceled);
      }
      process_.readAllStandardError();
      if (process_.state() == QProcess::NotRunning) {
        ThrowEnd();
      }
      process_.waitForBytesWritten(kWaitMs);
    }
  }
}

void WorkerProcess::Read(std::span<std::byte> bytes) {
  constexpr int kWaitMs = 50;
  while (!bytes.empty()) {
    if (is_canceled_()) {
      throw PluginFailure(Kind::kCanceled);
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

std::string WorkerProcess::ReadShortText(std::uint64_t length) {
  constexpr std::uint64_t kMaxTextLength = 64 << 10;
  if (length > kMaxTextLength) {
    throw PluginFailure(Kind::kDamaged);
  }
  std::string text = ReadText(length);
  std::ranges::replace_if(text, [](char c) { return static_cast<unsigned char>(c) < 0x20; }, ' ');
  return text;
}

void WorkerProcess::ReadEnd(std::uint64_t length) {
  if (length < sizeof(MulciberStatus)) {
    throw PluginFailure(Kind::kDamaged);
  }
  const auto status = ReadItem<MulciberStatus>();
  std::string message = ReadShortText(length - sizeof(status));
  switch (status) {
    case MULCIBER_OK:
      plugins_.Report(plugin_.id, false);
      return;
    case MULCIBER_CANNOT_READ:
      throw PluginFailure(Kind::kCannotOpen);
    case MULCIBER_OUT_OF_MEMORY:
      throw PluginFailure(Kind::kOutOfMemory);
    case MULCIBER_CANCELED:
      throw PluginFailure(Kind::kCanceled);
    default:
      throw PluginFailure(Kind::kImportFailed, std::move(message));
  }
}

void WorkerProcess::ThrowEnd() const {
  if (process_.exitStatus() == QProcess::NormalExit) {
    switch (process_.exitCode()) {
      case kExitTooMuchMemory:
        throw PluginFailure(Kind::kOutOfMemory);
      case kExitBadPlugin:
        throw PluginFailure(Kind::kBadPlugin, plugin_.name);
      default:
        break;
    }
  }
  plugins_.Report(plugin_.id, true);
  throw PluginFailure(Kind::kPluginCrashed, plugin_.name);
}

void WorkerProcess::Stop() {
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

}  // namespace mulciber
