#include "platform/process.h"

#ifdef _WIN32
#include <windows.h>
// Needs windows.h before it.
#include <fcntl.h>
#include <io.h>
#include <psapi.h>
#include <stdlib.h>
#else
#include <unistd.h>

#include <cerrno>
#ifdef __APPLE__
#include <mach/mach.h>
#include <sys/sysctl.h>
#else
#include <fstream>
#include <limits>
#include <string>
#endif
#endif

namespace mulciber {

#ifdef _WIN32

std::uint64_t PhysicalMemory() {
  MEMORYSTATUSEX status{};
  status.dwLength = sizeof(status);
  return GlobalMemoryStatusEx(&status) != 0 ? status.ullTotalPhys : 0;
}

std::uint64_t FreeMemory() {
  MEMORYSTATUSEX status{};
  status.dwLength = sizeof(status);
  return GlobalMemoryStatusEx(&status) != 0 ? status.ullAvailPhys : 0;
}

std::uint64_t MemoryInUse() {
  PROCESS_MEMORY_COUNTERS_EX counters{};
  return GetProcessMemoryInfo(GetCurrentProcess(),
                              reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              sizeof(counters)) != 0
             ? counters.PrivateUsage
             : 0;
}

std::FILE* TakeStandardOutput() {
  std::fflush(stdout);
  const int data = _dup(_fileno(stdout));
  if (data < 0 || _dup2(_fileno(stderr), _fileno(stdout)) < 0) {
    return nullptr;
  }
  _setmode(data, _O_BINARY);
  _setmode(_fileno(stdin), _O_BINARY);
  return _fdopen(data, "wb");
}

void WaitForInputToEnd() {
  // Not by reading. A library that is loaded meanwhile asks for the type of the input, and that
  // waits for the one who reads.
  constexpr DWORD kIntervalMs = 50;
  const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
  while (PeekNamedPipe(input, nullptr, 0, nullptr, nullptr, nullptr) != 0) {
    Sleep(kIntervalMs);
  }
}

void DisableCrashMessages() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
}

#else

std::uint64_t PhysicalMemory() {
#ifdef __APPLE__
  std::uint64_t bytes = 0;
  std::size_t size = sizeof(bytes);
  return sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) == 0 ? bytes : 0;
#else
  const auto pages = sysconf(_SC_PHYS_PAGES);
  const auto page_size = sysconf(_SC_PAGESIZE);
  return pages > 0 && page_size > 0
             ? static_cast<std::uint64_t>(pages) * static_cast<std::uint64_t>(page_size)
             : 0;
#endif
}

std::uint64_t FreeMemory() {
#ifdef __APPLE__
  vm_statistics64_data_t info{};
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  const mach_port_t host = mach_host_self();
  const kern_return_t result =
      host_statistics64(host, HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&info), &count);
  mach_port_deallocate(mach_task_self(), host);
  const auto page_size = sysconf(_SC_PAGESIZE);
  return result == KERN_SUCCESS && page_size > 0
             ? (std::uint64_t{info.free_count} + info.inactive_count) *
                   static_cast<std::uint64_t>(page_size)
             : 0;
#else
  // Lines such as "MemAvailable:   12345 kB".
  std::ifstream file("/proc/meminfo");
  std::string name;
  std::uint64_t kibibytes = 0;
  while (file >> name >> kibibytes) {
    if (name == "MemAvailable:") {
      return kibibytes * 1024;
    }
    file.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
  }
  return 0;
#endif
}

std::uint64_t MemoryInUse() {
#ifdef __APPLE__
  task_vm_info_data_t info{};
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  return task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) ==
                 KERN_SUCCESS
             ? info.phys_footprint
             : 0;
#else
  // The sizes of the address space and of what is in memory, in pages.
  std::ifstream file("/proc/self/statm");
  std::uint64_t total = 0;
  std::uint64_t resident = 0;
  const auto page_size = sysconf(_SC_PAGESIZE);
  return file >> total >> resident && page_size > 0
             ? resident * static_cast<std::uint64_t>(page_size)
             : 0;
#endif
}

std::FILE* TakeStandardOutput() {
  std::fflush(stdout);
  const int data = dup(STDOUT_FILENO);
  if (data < 0 || dup2(STDERR_FILENO, STDOUT_FILENO) < 0) {
    return nullptr;
  }
  return fdopen(data, "wb");
}

void WaitForInputToEnd() {
  char ignored = 0;
  ssize_t count = 0;
  do {
    count = read(STDIN_FILENO, &ignored, 1);
  } while (count > 0 || (count < 0 && errno == EINTR));
}

// These systems show none for programs without windows.
void DisableCrashMessages() {}

#endif

}  // namespace mulciber
