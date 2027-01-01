#include "worker/watch.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

#include "platform/process.h"
#include "plugins/worker_protocol.h"

namespace mulciber {
namespace {

constexpr std::chrono::milliseconds kInterval{20};
constexpr std::chrono::seconds kTimeToStop{2};

std::atomic_bool canceled = false;

}  // namespace

void EndNow(int code) { std::_Exit(code); }

void WatchMemory(std::uint64_t limit) {
  std::thread([limit] {
    while (MemoryInUse() <= limit) {
      std::this_thread::sleep_for(kInterval);
    }
    EndNow(kExitTooMuchMemory);
  }).detach();
}

void WatchInput() {
  std::thread([] {
    WaitForInputToEnd();
    canceled = true;
    std::this_thread::sleep_for(kTimeToStop);
    EndNow(kExitCanceled);
  }).detach();
}

bool IsCanceled() { return canceled; }

}  // namespace mulciber
