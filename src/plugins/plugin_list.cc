#include "plugins/plugin_list.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <algorithm>
#include <optional>
#include <system_error>
#include <utility>

#include "mulciber_plugin.h"
#include "platform/shared_library.h"

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcPlugins, "mulciber.plugins")

std::filesystem::path ToPath(const QString& text) { return {text.toStdU16String()}; }

std::optional<PluginInfo> ReadManifest(const std::filesystem::path& folder) {
  constexpr qint64 kMaxSize = 1 << 20;
  QFile file(folder / "plugin.json");
  if (!file.open(QIODevice::ReadOnly)) {
    return std::nullopt;
  }
  const QJsonObject root = QJsonDocument::fromJson(file.read(kMaxSize)).object();
  const auto text = [&root](const char* key) {
    return root.value(QLatin1StringView(key)).toString().toStdString();
  };
  const std::string version =
      std::to_string(MULCIBER_INTERFACE_MAJOR) + "." + std::to_string(MULCIBER_INTERFACE_MINOR);
  const std::string entry = text("entry");
  if (text("id").empty() || text("name").empty() || text("interface") != version ||
      text("kind") != "native" || entry.empty() ||
      entry.find_first_of("/\\:.") != std::string::npos) {
    return std::nullopt;
  }
  const QJsonArray provides = root.value(QLatin1StringView("provides")).toArray();
  PluginInfo info{.id = text("id"),
                  .name = text("name"),
                  .version = text("version"),
                  .author = text("author"),
                  .license = text("license"),
                  .formats = {},
                  .imports = provides.contains(QLatin1StringView("importer")),
                  .exports = provides.contains(QLatin1StringView("exporter")),
                  .library = folder / SharedLibraryName(entry)};
  for (const auto& value : root.value(QLatin1StringView("formats")).toArray()) {
    const QJsonObject object = value.toObject();
    const auto extensions = [&object](const char* key) {
      std::vector<std::string> result;
      for (const auto& extension : object.value(QLatin1StringView(key)).toArray()) {
        result.push_back(extension.toString().toLower().toStdString());
      }
      return result;
    };
    PluginInfo::Format format{object.value(QLatin1StringView("name")).toString().toStdString(),
                              extensions("extensions"), extensions("companions")};
    info.formats.push_back(std::move(format));
  }
  return info;
}

}  // namespace

bool PluginInfo::Reads(std::string_view extension) const {
  return imports && std::ranges::any_of(formats, [extension](const Format& format) {
           return std::ranges::find(format.extensions, extension) != format.extensions.end();
         });
}

const PluginInfo::Format* PluginInfo::FormatToWrite(std::string_view extension) const {
  const auto found = std::ranges::find_if(formats, [extension](const Format& format) {
    return std::ranges::find(format.extensions, extension) != format.extensions.end();
  });
  return exports && found != formats.end() ? &*found : nullptr;
}

PluginPlaces PluginPlaces::Standard() {
  const std::filesystem::path app = ToPath(QCoreApplication::applicationDirPath());
  std::filesystem::path worker = app / "mulciber_worker";
  worker += ToPath(QCoreApplication::applicationFilePath()).extension();
  // In a macOS app, only programs may be beside the app.
  const std::filesystem::path in_bundle = app.parent_path() / "Resources" / "plugins";
  std::error_code error;
  return {worker,
          std::filesystem::is_directory(in_bundle, error) ? in_bundle : app / "mulciber_plugins"};
}

PluginList::PluginList(const PluginPlaces& places) : worker_(places.worker) {
  std::error_code error;
  for (std::filesystem::directory_iterator entry(places.folder, error), end; !error && entry != end;
       entry.increment(error)) {
    std::error_code type_error;
    if (!entry->is_directory(type_error)) {
      continue;
    }
    if (auto info = ReadManifest(entry->path())) {
      plugins_.push_back(*std::move(info));
    } else {
      qCWarning(lcPlugins) << "a plugin has no usable plugin.json";
    }
  }
  std::ranges::sort(plugins_, {}, &PluginInfo::id);
  if (plugins_.empty()) {
    qCWarning(lcPlugins) << "no plugins were found";
  }
}

}  // namespace mulciber
