#pragma once

// PORT10: DirectComposition hwnd targets and other shared visuals, the kernel's side (docs/dcomp-plan.md §2.6, §5.4 item
// 2; D2f, D5a).
//
// An application's IDCompositionDevice::CreateTargetForHwnd makes a shared system visual in the kernel's system channel;
// win32k opens a handle to it in this process and names it on the port (0x40000044, OpenDWM's 0x4F000011, then
// dwmredir's WINDOWNODE_ATTACHDCOMPTARGET). NtDCompositionReferenceSharedResourceOnDwmChannel turns the handle into the
// visual's kernel channel and its handle there, the names the decoder (DCompDecoder.h) gives it: 10240's dwmredir does the
// same on its kernel DWM channel (CWindowContext::CreateDCompositionHwndTarget 0x180006938). Ours has one DWM channel, made
// for these references only, the first time one is asked for.
//
// The kernel adds each reference to the DWM channel's next batch (win32kbase
// NtDCompositionReferenceSharedResourceOnDwmChannel 0x1C001B590, CBatch::AddSystemResourceRef 0x1C0056238): it keeps the
// system visual alive until the DWM has the batch that names it, and goes when that batch goes back, at the ConfirmFrame
// of the frame that retrieved it. 10240's dwmredir commits its channel after the reference (10240 dwmcore
// CChannel::Commit 0x18006C444: NtDCompositionSubmitDWMBatch); ours submits the DWM channel's batch at once, with no
// commands of its own (a null batch object): it comes back as a DWM batch header in the next frame's list (KernelFrame),
// with nothing to decode. Our copy of the visual is the decoder's, which the window node holds.
//
// The same channel carries OpenDWM's ordered batches (SubmitOrder; CCrossThreadComposition::EnqueueBatch): a batch whose
// 8 bytes are the sequence number of one of the composition's own batches, which KernelFrame finds in the frame's list
// among the applications' batches, where that batch then runs.
//
// A visual an application shares with the DWM for a thumbnail (0x40000050, OpenDWM's VISUAL_ATTACHTOSHAREDVISUAL;
// SharedVisuals.h) is a shared system visual too, and is referenced the same way (10240's dwmredir:
// DuplicateSharedResourceOnChannel in CWindowManager::RegisterSharedThumbnailVisual 0x1800035DC).

#include <windows.h>

namespace DCompTargets
{
// The kernel channel and handle of the visual hTarget names (a handle of this process; the caller keeps it). False when
// this build has no targets or the handle is not one.
bool Reference(HANDLE hTarget, UINT *pChannel, UINT *pHandle);

// From any thread: a batch of the DWM channel holding sequence. False when this build has no DWM channel or the kernel
// refused.
bool SubmitOrder(UINT64 sequence);

// Tests: the DWM channel forgotten.
void Reset();
}
