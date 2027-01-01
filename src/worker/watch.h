#ifndef MULCIBER_WORKER_WATCH_H_
#define MULCIBER_WORKER_WATCH_H_

#include <cstdint>

// What ends a worker from outside, even while a plugin is busy. Each has a thread of its own, which
// runs until the program ends.

namespace mulciber {

// Ends this program at once, without waiting for other threads or for a plugin.
[[noreturn]] void EndNow(int code);

// Ends this program once it uses more than `limit` bytes.
void WatchMemory(std::uint64_t limit);

// The app closes our input to cancel. That also happens if the app itself ends. Then IsCanceled()
// becomes true, and two seconds later this program ends. Call it after everything was read.
void WatchInput();
bool IsCanceled();

}  // namespace mulciber

#endif  // MULCIBER_WORKER_WATCH_H_
