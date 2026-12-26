#ifndef MULCIBER_CORE_IO_LOAD_ERROR_H_
#define MULCIBER_CORE_IO_LOAD_ERROR_H_

#include <string>

namespace mulciber {

struct LoadError {
  enum class Kind {
    kCannotOpen,
    kNotAPackage,
    kNoModel,               // A package, but without a 3D model.
    kNothingToShow,         // A model without any objects.
    kOnlySliced,            // The same, but with G-code.
    kDamaged,               // `detail` is the package part.
    kUnsupportedExtension,  // `detail` is the extension that the file needs.
    kEncrypted,
    kTooLarge,
    kOutOfMemory,
    kCanceled,
    // Only from ImportFile():
    kUnknownFormat,
    kImportFailed,   // `detail` is the reason, in English, or empty.
    kPluginCrashed,  // `detail` is the plugin, here and below.
    kBadPlugin,      // It can't be loaded.
    kNoWorker,       // The program that runs plugins can't be started.
  };

  Kind kind = Kind::kDamaged;
  std::string detail;

  friend bool operator==(const LoadError&, const LoadError&) = default;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_LOAD_ERROR_H_
