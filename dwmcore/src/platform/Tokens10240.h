#pragma once

// PORT10: the token adapter (docs/win10-plan.md §6, Phase 4; the user's choice of 2026-11-08). 10240 and 19041-19045:
// it stands on KernelFrame (KernelFrame.h). 19041's legacy tokens are 10240's: the same 16-byte header and the same
// unions for the models below (19041 dwmcore CLegacySurfaceManager::ProcessToken 0x18009C7DC,
// CGdiSpriteBitmap::ProcessPresentHistoryToken 0x18009C318; docs/win10-19041-plan.md §7 Q2).
//
// Windows 7's dwmcore learns that a redirected GDI window changed from present-history tokens: gdi32 #1011
// DwmGetNotificationTokens hands it the tokens win32k queued for system-memory surfaces (D3DKMT_PM_REDIRECTED_GDI_SYSMEM,
// woken by RegisterSessionPort's event), and D3DKMTGetPresentHistory those of each adapter (woken by
// D3DKMTGetPresentQueueEvent's events). 10240's win32k still queues the same tokens, but only its DirectComposition
// kernel drains them, into frames: a DWM thread sits in NtTokenManagerThread, which moves the GDI tokens
// (GreSfmGetNotificationTokens) and the adapters' present history (CTokenManager::ProcessDxgkAdapterTokens) into a
// legacy token buffer and sets the token manager's "tokens ready" event; each kernel frame copies them into the token
// manager's section (NtDCompositionGetFrameLegacyTokens). KernelFrame runs both and hands each token here.
//
// The adapter gives Windows 7's code what it asked for, in Windows 7's form (the token header lost the 8-byte
// CompositionBindingId of WDDM 1.2, so every union moves back 8 bytes):
//   - gdi32 #1011: the GDI_SYSMEM tokens, 32 bytes each (10240's are 40);
//   - D3DKMTGetPresentHistory: the REDIRECTED_GDI tokens, the REDIRECTED_BLT tokens of windowed DX swap chains, which
//     blt into their window's redirection surface, and the REDIRECTED_VISTABLT tokens of presents to a window's shared
//     surface ring (Windows 7's dwmcore handles both as 10240's does), and the SCREENCAPTUREFENCE tokens a GDI read of
//     the screen waits for; never the adapter's own queue, which the token thread drains;
//   - D3DKMTGetPresentQueueEvent: the "tokens ready" event (a new handle each time), so the partition manager wakes.
// The flip and other DX models are dropped: the DX-client path (Windows 7's flip model) is off on 10240 (Phase 2).
// When KernelFrame does not run (not the registered DWM: hosted mode; another build), the three calls do what they did
// before the adapter: the original call, and no notification tokens.

#include <windows.h>

namespace Tokens10240
{
// A kernel frame's legacy token, in 10240's form (16-byte header, cb bytes): queued in Windows 7's form, or dropped.
void TakeToken(const BYTE *pToken, UINT cb);

// gdi32 #1011's place. TRUE with *pcTokens tokens of 32 bytes; FALSE with ERROR_INSUFFICIENT_BUFFER when more remain
// (the next call returns them), as Windows 7's GreSfmGetNotificationTokens. The tokens are those of the kernel frames
// begun so far (KernelFrame::Begin, at the start of the composition pass that reads them). Returns false when
// KernelFrame does not run (the caller then answers as before).
bool GetNotificationTokens(UINT cbBuffer, UINT *pcTokens, BYTE *pBuffer, BOOL *pfResult);

// D3DKMTGetPresentHistory's place (pHistory: D3DKMT_GETPRESENTHISTORY). False when KernelFrame does not run.
bool GetPresentHistory(void *pHistory, LONG *pStatus);

// D3DKMTGetPresentQueueEvent's place: a new SYNCHRONIZE handle to the "tokens ready" event. False when KernelFrame does
// not run.
bool GetPresentQueueEvent(HANDLE *phEvent);

// True on the builds whose dwmcore keeps no valid region for a window's surface (19041-19045): what win32k names may be
// shown as it is. 19041's CGdiSpriteBitmap::ProcessPresentHistoryToken (0x18009C318) only adds a dirty region, and its
// blt tokens carry none (hLogicalSurface 0, NumRects 0); 10240's dwmcore keeps CBitmapOfDeviceBitmaps' valid regions,
// as Windows 7's. A resized window's new surface is named once its paint is in (win32kfull GreWindowResizeStarted
// 0x1C026CB90 holds its UpdateSprites until the paint's SURFACECOMPLETE token, CheckAndProcessSurfaceComplete
// 0x1C026B5A0, sends them with 0x100), while the GDI tokens that would make it valid come frames later.
bool SurfaceIsShownWhenNamed();

// The token counts, into the takeover log (KernelFrame logs them with its own).
void LogCounts();

// Tests: forget the pending tokens and the counts.
void ResetForTests();
}
