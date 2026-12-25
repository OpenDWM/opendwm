#pragma once

// OpenDWM (docs/dcomp-plan.md D5a): the DWM's visuals shown inside applications' DirectComposition trees.
//
// 10240 shows a window thumbnail in the shell's tree (Task View, Alt+Tab) by putting udwm's thumbnail visual under a visual
// the application shares with the DWM (dwmapi's DwmpCreateSharedThumbnailVisual; 10240 udwm
// CWindowList::RegisterSharedThumbnailVisual 0x18002BF40, VisualCollection::InsertRelative on the shared visual). Ours:
// udwm's VISUAL_ATTACHTOSHAREDVISUAL names the shared visual by the handle win32k opened for the DWM; the kernel turns it
// into the visual's channel and handle (DCompTargets::Reference), and the visual goes under the decoder's copy of it, above
// its children, once the decoder has made it. That is usually a frame later: the kernel sends the shared visual's creation
// after the registration (the D0 tapes), and our clients' channels are not ordered with the kernel's stream (§5.2).
//
// An attachment holds a reference on both visuals until DETACH: the visual stays where the sender put it while the
// application changes its tree, and goes when the sender takes it out. It follows its channel and handle: when the decoder
// no longer has the shared visual there (deleted, or deleted and another made under the same handle in the same frame),
// the attachment waits for, or moves to, the visual the handle names next. The command is OpenDWM's on every build; on one
// without DirectComposition the handle names nothing and the visual stays where it is. Everything runs on the
// composition thread.

#include <windows.h>

class CMilVisual;

namespace SharedVisuals
{
// pVisual goes under the visual hShared names (closed here), in place of an earlier attachment of pVisual.
void Attach(CMilVisual *pVisual, HANDLE hShared);
// pVisual out of its shared visual, if it is in one or waiting for one.
void Detach(CMilVisual *pVisual);
// After a kernel frame: the attachments whose shared visual the frame's commands made, deleted or replaced.
void ResolvePending();
// Diagnostics and tests: the attachments, and those still waiting for their shared visual; into the log (DCompDump),
// each with its shared visual's ancestors.
void Dump();
UINT Count();
UINT PendingCount();
// Every attachment let go: the decoder closing its channels (another desktop composition), tests.
void Reset();
}
