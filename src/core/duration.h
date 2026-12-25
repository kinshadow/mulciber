#ifndef MULCIBER_CORE_DURATION_H_
#define MULCIBER_CORE_DURATION_H_

#include <chrono>
#include <string>

namespace mulciber {

// Formats a playback position as "m:ss", or "h:mm:ss" from one hour. Rounds down to whole seconds,
// and treats negative values as zero.
std::string FormatDuration(std::chrono::milliseconds duration);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DURATION_H_
