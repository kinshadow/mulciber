// What the worker for Python plugins can't do in Python. See sdk/python/mulciber/_worker.py, which
// loads this library.
#include <cstdint>

#include "mulciber_plugin.h"
#include "platform/process.h"
#include "worker/watch.h"

extern "C" {
// Named like the other functions in C.
// NOLINTBEGIN(readability-identifier-naming)

// Also while a plugin is in a long call, during which no other Python code runs.
MULCIBER_EXPORT void mulciber_watch_memory(std::uint64_t limit) {
  mulciber::DisableCrashMessages();
  mulciber::WatchMemory(limit);
}

MULCIBER_EXPORT void mulciber_watch_input() { mulciber::WatchInput(); }

MULCIBER_EXPORT std::int32_t mulciber_is_canceled() { return mulciber::IsCanceled() ? 1 : 0; }

// NOLINTEND(readability-identifier-naming)
}  // extern "C"
