#pragma once

// PORT10: what the platform layer reads about a DXGI adapter that Windows 7's way cannot (CDXGIAdapterLimited).

#include <windows.h>

namespace Platform
{
// The kernel handle (D3DKMT_HANDLE) of the adapter luid, opened by its LUID: an adapter without outputs too, which
// Windows 7 can open only through an output. False on Windows 7, whose gdi32 lacks D3DKMTOpenAdapterFromLuid, and when
// the adapter cannot be opened. The caller closes the handle (D3DKMTCloseAdapter).
bool OpenAdapterByLuid(const LUID &luid, UINT *phAdapter);

// The WDDM version of the driver of the adapter luid (KMTQAITYPE_DRIVERVERSION), as 10240 reads every adapter's
// (CDXGIAdapterLimited::GetKMTDriverVersion 0x18008E794). For an adapter without outputs, which Windows 7 leaves at 0:
// the Basic Render Driver that WARP clients render on. 0 when the adapter cannot be opened or queried.
UINT GetAdapterDriverVersion(const LUID &luid);

// Whether the kernel adapter hAdapter (a D3DKMT handle) is an indirect display adapter: an IddCx driver's, such as the
// WDDM remote display RdpIdd or a USB, wireless or virtual monitor (KMTQAITYPE_ADAPTERTYPE, IndirectDisplayDevice).
// Such a display is a DXGI output of the adapter that renders it, its render adapter, while its GDI name opens the
// indirect display adapter, which renders nothing (../../docs/rdp-plan.md §8.2, §8.4). False on Windows 7, which has
// neither indirect displays nor the query, and when the query fails.
bool IsIndirectDisplayAdapter(UINT hAdapter);

// Tests: a stand-in for the kernel's adapter type query (an NTSTATUS, and D3DKMT_ADAPTERTYPE's bits in *pType); nullptr
// goes back to the kernel's.
typedef LONG (*PFN_QueryAdapterTypeForTests)(UINT hAdapter, UINT *pType);
void SetAdapterTypeQueryForTests(PFN_QueryAdapterTypeForTests pfnQuery);
}
