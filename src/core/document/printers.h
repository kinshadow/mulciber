#ifndef MULCIBER_CORE_DOCUMENT_PRINTERS_H_
#define MULCIBER_CORE_DOCUMENT_PRINTERS_H_

#include <string>
#include <vector>

#include "core/document/document.h"

namespace mulciber {

struct NamedBed {
  std::string name;
  Bed bed;
};

// The plates of common printers. Printers with the same plate share an entry, so no two are alike.
[[nodiscard]] const std::vector<NamedBed>& CommonBeds();

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PRINTERS_H_
