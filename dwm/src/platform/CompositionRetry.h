#pragma once

// PORT10: composition is tried again after a render-thread failure (docs/win10-plan.md §6, 2026-11-27, Remote Desktop).
//
// Windows 7's dwm.exe turns composition off when dwmcore reports a render-thread failure (MIL message 0xE), until the
// next display change or restart. On Windows 10 such a failure follows every return of a session to the console: the
// display change comes before the display can take a swap chain (IDXGIFactoryDWM::CreateSwapChain answers
// DXGI_ERROR_NOT_CURRENTLY_AVAILABLE for about a second), and with Windows 7's rule the session stayed uncomposed,
// while 10240's DWM keeps composing. Here the failure is followed by new attempts, 0.5 s to 16 s apart, six in all; a
// display change makes all six available again. An attempt clears the failure and nothing else, then decides again
// (0x40000039, ProcessModeChange on the port thread): composition turned off by the user, an application, policy, poor
// performance or the memory limit stays off.
//
// Windows 7: nothing.

namespace CompositionRetry
{
// dwmcore reported a render-thread failure and ProcessModeChange took composition down: the next attempt, if one is
// left.
void RenderThreadFailed();

// A display change: the attempts start again.
void DisplayChanged();

// Tests: no attempt pending or made.
void ResetForTests();
}
