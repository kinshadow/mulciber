#include "platform/running_mark.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace mulciber {

void MarkAsRunning() {
#ifdef _WIN32
  // The same names as AppMutex in packaging/windows/mulciber.iss. The second is seen by an
  // installer that another user started. Windows closes them when the app ends.
  CreateMutexW(nullptr, FALSE, L"io.github.kinshadow.mulciber");
  CreateMutexW(nullptr, FALSE, L"Global\\io.github.kinshadow.mulciber");
#endif
}

void LetOthersComeToFront() {
#ifdef _WIN32
  AllowSetForegroundWindow(ASFW_ANY);
#endif
}

}  // namespace mulciber
