#pragma once

// Free functions and globals (docs/Globals.md).

#include <windows.h>
#include <dxgi.h>

// docs/Globals.md §2: bit 0 draws each copied rectangle into the display (DwmIndirectSetDebugFlag, or the registry
// value DwmDirectRenderingFlags).
extern UINT g_uiDwmDirectRenderingFlags;
const UINT c_uiDebugRectangles = 0x1;

// docs/Globals.md §3: a DWORD of HKLM\SYSTEM\CurrentControlSet\Control\Terminal Server\WinStations. *puVal is left
// alone when the value is missing; S_OK unless the key cannot be opened.
HRESULT ReadRegistryUINT(PCWSTR pszSetting, UINT *puVal);

// docs/Globals.md §4: the display driver's side.
// The first display device whose string is the build's remote display driver's ("RDPUDD Chained DD"), into
// pszDevice[cchDevice]; E_UNEXPECTED when there is none.
HRESULT GetRDPMirrorDeviceName(PWSTR pszDevice, size_t cchDevice);
// One escape 0x101C to pszDevice's driver (the whole display's when pszDevice is null), in a DC of its own.
HRESULT SendToDisplayDriverEx(int cbIn, const void *pvIn, PCWSTR pszDevice);

// docs/Globals.md §5: the debug rectangle, hatched every 15 pixels (bHatch 0: vertical lines, 1: horizontal lines,
// 2 and above: both).
void DrawRectangleToDC(HDC hdc, RECT rc, HPEN hpen, BYTE bHatch);

// docs/Globals.md §6: the output of adapter pAdapter named pszDevice, if any: its mode into *pMode.
HRESULT EnumerateOutputs(IDXGIAdapter1 *pAdapter, PCWSTR pszDevice, DXGI_MODE_DESC *pMode);
