#include "core/duration.h"

#include <algorithm>
#include <cstdint>

namespace mulciber {
namespace {

std::string TwoDigits(std::int64_t value) {
  return (value < 10 ? "0" : "") + std::to_string(value);
}

}  // namespace

std::string FormatDuration(std::chrono::milliseconds duration) {
  const auto total =
      std::max<std::int64_t>(0, std::chrono::duration_cast<std::chrono::seconds>(duration).count());
  const auto hours = total / 3600;
  const auto minutes = total / 60 % 60;
  const auto seconds = total % 60;

  if (hours > 0) {
    return std::to_string(hours) + ":" + TwoDigits(minutes) + ":" + TwoDigits(seconds);
  }
  return std::to_string(minutes) + ":" + TwoDigits(seconds);
}

}  // namespace mulciber
