#pragma once

// PORT10: a diagnostic for a takeover (docs/dcomp-plan.md D2g): the decoded visual trees under the DirectComposition hwnd
// targets, into dwmcore's log (Log.h). For each target attached to a window node: the node's ancestors up to the top of
// its tree (a hidden window's top is not the desktop's), then the target's subtree, each visual with its offset, size,
// opacity, transform, clip, content and the screen rectangle its content covers; then every animation (D3), keyframe
// animation and command without support. Taken when
// HKLM\SOFTWARE\OpenDWM DumpDComp (a DWORD) changes: `reg add HKLM\SOFTWARE\OpenDWM /v DumpDComp /t REG_DWORD /d <n> /f`,
// elevated.

#include <windows.h>

namespace DCompDump
{
// From the composition thread (KernelFrame), each frame before its batches: reads the value at most once a second, dumps
// when it changed. It also reads TraceDComp (a DWORD n): when it changes to n, Trace logs the next n commands it keeps
// (D5c); and at the first read, TraceDCompAtStart (n): a trace of the DWM's first n, from its first frame (the kernel's
// replay of the applications' trees).
void Poll();

// A line of the trace for the platform layer (DCompSurfaces), while a trace runs; it counts as a traced command.
void TraceLine(const wchar_t *pszFormat, ...);

// Each command of an application channel, before it runs (DCompDecoder::Decode): while a trace runs, the commands that
// make or change transforms, animation bindings and manipulation transforms, with the resources of their handles as the
// dump names them.
void Trace(UINT channel, const BYTE *pCommand, UINT cbCommand);

// The trees now.
void Dump();
}
