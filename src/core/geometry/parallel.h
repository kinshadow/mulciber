#ifndef MULCIBER_CORE_GEOMETRY_PARALLEL_H_
#define MULCIBER_CORE_GEOMETRY_PARALLEL_H_

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace mulciber {

// Calls `work` once with each number below `count`, on all processor cores, in any order. If it
// throws, the rest is left out, and one of the exceptions comes out of this. `meanwhile` is called
// on this thread now and then with the part that is done, from 0 to 1, and may throw too.
template <typename Work, typename Meanwhile>
void ForEachInParallel(std::size_t count, const Work& work, const Meanwhile& meanwhile) {
  constexpr std::size_t kMostThreads = 16;
  // Few enough that the last ones to finish don't take long.
  const std::size_t chunk = std::clamp<std::size_t>(count / 512, 1, 1024);
  std::atomic<std::size_t> next = 0;
  std::atomic<bool> has_failed = false;
  std::exception_ptr failure;
  std::mutex mutex;
  const auto run = [&](bool is_caller) {
    try {
      while (!has_failed) {
        const std::size_t first = next.fetch_add(chunk);
        if (first >= count) {
          return;
        }
        if (is_caller) {
          meanwhile(static_cast<double>(first) / static_cast<double>(count));
        }
        for (std::size_t i = first; i < std::min(first + chunk, count); ++i) {
          work(i);
        }
      }
    } catch (...) {
      const std::lock_guard lock(mutex);
      has_failed = true;
      failure = std::current_exception();
    }
  };
  const std::size_t threads = std::min(
      {std::max<std::size_t>(std::thread::hardware_concurrency(), 1), kMostThreads, count / chunk});
  std::vector<std::thread> others;
  others.reserve(threads);
  for (std::size_t i = 1; i < threads; ++i) {
    try {
      others.emplace_back(run, false);
    } catch (const std::exception&) {
      break;  // The system has no more. Those that there are do it all.
    }
  }
  run(true);
  for (std::thread& other : others) {
    other.join();
  }
  if (failure) {
    std::rethrow_exception(failure);
  }
}

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_PARALLEL_H_
