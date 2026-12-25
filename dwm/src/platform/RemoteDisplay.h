#pragma once

// The remote display driver of each build (../../docs/rdp-plan.md D5): the device a remote session's desktop goes to,
// through rdsdwmdr and CDWMOffScreenSwapChain. Only the device's name is per build; the path is the same on all.

#include <windows.h>

namespace Platform
{
// Whether pszDeviceString (DISPLAY_DEVICEW::DeviceString) is the build's remote display driver: Windows 7's "RDPDD
// Chained DD", 10240's and 19041-19045's "RDPUDD Chained DD"; a later build after its audit (../../docs/rdp-plan.md
// step 7). Elsewhere a remote session keeps Windows 7's rule: no composition.
bool IsRemoteDisplayDriver(PCWSTR pszDeviceString);
}
