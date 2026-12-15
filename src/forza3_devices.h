// forza3 - extra guest devices a retail console has (see forza3_devices.cpp).
#pragma once

namespace rex {
class Runtime;
}

namespace forza3 {
// Mounts the hard-drive utility partition as cache:\. Call before the module launches.
void MountUtilityDrive(rex::Runtime* runtime);
}  // namespace forza3
