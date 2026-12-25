#include "ui/formatter.h"

#include <chrono>

#include "core/duration.h"

namespace mulciber {

QString Formatter::duration(qint64 milliseconds) {
  return QString::fromStdString(FormatDuration(std::chrono::milliseconds(milliseconds)));
}

}  // namespace mulciber
