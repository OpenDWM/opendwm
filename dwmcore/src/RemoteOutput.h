#pragma once

// rdsdwmdr.dll, OpenDWM's remote output (../../rdsdwmdr/docs/rdsdwmdr.md; docs/CDWMOffScreenSwapChain.md). Loaded on
// first use from dwmcore's own folder, never from System32, whose rdsdwmdr is Windows' (another module, not ours).

#include "RemotingIndirect.h"

namespace RemoteOutput
{
// The mode of the remote display's DXGI output (DwmIndirectOutput): 60 Hz, BGRA, progressive; the size is not set.
HRESULT GetOutputMode(PCWSTR pszDevice, DXGI_MODE_DESC *pMode);

// A remote surface (DwmIndirectCreate). The section is rdsdwmdr's from the call on, whatever the result.
HRESULT CreateIndirect(const DWMIndirectCreateContext &context, IDWMRemotingIndirect **ppIndirect);

// The adapter that renders the display pszDevice, where Windows 7 opens a display's adapter from its DC hdc (the token
// thread's adapters, the present history): the adapter behind hdc, except for two displays, which get the adapter of
// the DXGI output that shows them, the one CDisplaySet::ArrangeDXAdapters gives them: the session's remote display,
// whose DC has no adapter (hdc nullptr), and, PORT10, an indirect display, whose DC's adapter renders nothing
// (../../docs/rdp-plan.md §8.4). The output's adapter is opened by its LUID through its device interface, as dxgi.dll
// opens adapters, on every build. The result is an NTSTATUS, with the adapter's D3DKMT handle and LUID on success:
// D3DKMTOpenAdapterFromHdc's failure, or STATUS_NOT_FOUND (0xC0000225) without such an output or adapter.
LONG OpenRenderAdapter(PCWSTR pszDevice, HDC hdc, UINT *phAdapter, LUID *pLuid);

// Tests: stand-ins for the two exports; nullptr for both goes back to rdsdwmdr's.
void SetForTests(PFN_DwmIndirectCreate pfnCreate, PFN_DwmIndirectOutput pfnOutput);
}
