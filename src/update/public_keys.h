#ifndef MULCIBER_UPDATE_PUBLIC_KEYS_H_
#define MULCIBER_UPDATE_PUBLIC_KEYS_H_

#include <vector>

#include "update/manifest.h"

namespace mulciber {

// The public halves of the keys that sign updates: the one in use, and a spare one in case that is
// lost or stolen. The secret halves are never on GitHub (SC5); see tools/sign_update.py. Without
// any key, the app can't update itself, and shows the download page instead.
inline std::vector<PublicKey> UpdateKeys() { return {}; }

}  // namespace mulciber

#endif  // MULCIBER_UPDATE_PUBLIC_KEYS_H_
