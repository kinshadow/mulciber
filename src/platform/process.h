#ifndef MULCIBER_PLATFORM_PROCESS_H_
#define MULCIBER_PLATFORM_PROCESS_H_

#include <cstdint>
#include <cstdio>

namespace mulciber {

// The memory of this computer in bytes, or 0 if that isn't known.
std::uint64_t PhysicalMemory();

// How much of it programs can still get without slowing the computer down, or 0 if that isn't
// known.
std::uint64_t FreeMemory();

// The memory that this program uses now in bytes, or 0 if that isn't known.
std::uint64_t MemoryInUse();

// Takes over the standard output for data. Whatever else prints to it afterwards, such as a
// library, goes to the standard error output instead. Both input and output no longer change line
// ends. Returns null if it fails.
std::FILE* TakeStandardOutput();

// Waits until whoever writes to the standard input has closed it, or is gone. Call it only after
// everything in it was read. Meanwhile, others can load libraries.
void WaitForInputToEnd();

// Ends quietly after a crash, instead of showing a message from the system.
void DisableCrashMessages();

}  // namespace mulciber

#endif  // MULCIBER_PLATFORM_PROCESS_H_
