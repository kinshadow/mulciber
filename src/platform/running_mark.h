#ifndef MULCIBER_PLATFORM_RUNNING_MARK_H_
#define MULCIBER_PLATFORM_RUNNING_MARK_H_

namespace mulciber {

// Lets the Windows installer see that the app is running, until it ends, so that it can ask the
// user to close it. Does nothing on other systems.
void MarkAsRunning();

}  // namespace mulciber

#endif  // MULCIBER_PLATFORM_RUNNING_MARK_H_
