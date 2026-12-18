// forza3 - Disc 2 content install (see forza3_disc2.cpp).
#pragma once

namespace rex {
class Runtime;
}

namespace forza3 {
// Installs the disc 2 DLC packages that aren't installed yet. Call after the XEX is loaded (title ID known)
// and before the module launches. False if a package failed to install.
bool InstallDisc2Content(rex::Runtime* runtime);
}  // namespace forza3
