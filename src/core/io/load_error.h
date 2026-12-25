#ifndef MULCIBER_CORE_IO_LOAD_ERROR_H_
#define MULCIBER_CORE_IO_LOAD_ERROR_H_

#include <string>

namespace mulciber {

struct LoadError {
  enum class Kind {
    kCannotOpen,
    kNotAPackage,
    kNoModel,               // A package, but without a 3D model.
    kNothingToShow,         // A model without any objects, such as a sliced file.
    kDamaged,               // `detail` is the package part.
    kUnsupportedExtension,  // `detail` is the extension that the file needs.
    kEncrypted,
    kTooLarge,
    kOutOfMemory,
    kCanceled,
  };

  Kind kind = Kind::kDamaged;
  std::string detail;

  friend bool operator==(const LoadError&, const LoadError&) = default;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_LOAD_ERROR_H_
