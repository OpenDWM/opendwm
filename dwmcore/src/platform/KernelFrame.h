#pragma once

// PORT10: the kernel's DirectComposition frame (docs/dcomp-plan.md §2.4, §5.1, §5.2; phase D1). Its system calls are
// dcomp.dll ordinals on 10240 and win32u.dll names on 19041-19045 (Bindings.inl), whose frame info and token thread
// arguments are larger (docs/win10-19041-plan.md §7 Q2); on Windows 7, in hosted mode (not the registered DWM) and on a
// build without them, it does not run and every call below does nothing. 19041 has no DirectComposition stream yet
// (DCompStream.h): its batches still go back to their applications, unread.
//
// On 10240 the DWM holds the session's DirectComposition connection, and every application's DirectComposition
// commits reach it as batches of that connection's frames. 10240's dwmcore runs each frame as (the D0 tapes,
// docs/dcomp-plan.md §10):
//   NtDCompositionBeginFrame(connection, info, &id)          the frame's times; the token manager's buffer goes to it
//   NtDCompositionGetConnectionBatch(connection, &id, &list) the batches committed since the last frame: a header list
//   NtDCompositionGetFrameLegacyTokens(&id, &count, &more)   the GDI redirection tokens (Tokens10240.h), into the section
//   NtDCompositionGetFrameSurfaceUpdates(&id, &count, &more) the composition surfaces' updates, into the same section
//   ... compose, present ...
//   NtDCompositionConfirmFrame(connection, &id)              every retrieved batch goes back to its application (until
//                                                            then a commit waits in WaitForChannel), the batches' pool
//                                                            views leave this process, closed channels are destroyed
//   NtDCompositionRetireFrame(connection, &id, &stats)       a presented frame the displays showed; the statistics
//                                                            reach the applications; older frames are released too
//   or NtDCompositionDiscardFrame(connection, &id)           a frame never presented, after ConfirmFrame
// Without ConfirmFrame no batch would ever go back: each one keeps a 4 KB pool section mapped into this process, and
// a client stalls when its quota runs out (docs/dcomp-plan.md §3, Qd6).
//
// The frame is ours: one kernel frame per composition pass of the composition that reads the present history (the
// desktop's), begun before its own clients' batches are processed (CCrossThreadComposition::OnBeginComposition), keyed
// by the vblank scheduler's frame record (CFrameInfo), confirmed once its present is made (shown or occluded, as 10240's
// CComposition::ProcessPostPresent 0x18004CB20 confirms after every present), retired when the scheduler retires it,
// discarded when it has nothing to present or is flushed (CPartitionVerticalBlankScheduler).
//
// The header list is read with the build's format (DCompStream.h): the channels opened and closed, and each application
// batch's commands, go to the decoder (DCompDecoder.h, D2); a DWM batch header with one of our sequence numbers
// (SubmitOrder) processes our own batches up to it there (OrderedBatches), which makes them OpenDWM's commands on the desktop
// composition, except PARTITION_SYNCHRONIZE, whose event is set and closed here as 10240's dwmcore does (Qd8). A
// command that carries a handle the kernel opened in this process (a shared section, a composition surface, an input
// sink) has it closed: dwmcore keeps its own copy or view when it needs one. The surface updates go to DCompSurfaces
// (DCompSurfaces.h), which opens the surfaces' buffers on the desktop composition's device and releases the updates'
// GPU fences within the frame. The legacy tokens go to the
// token adapter (Tokens10240.h).
//
// KernelFrame also owns the floor the token adapter stands on: the token manager's section and "tokens ready" event,
// its thread (NtTokenManagerThread), and the connection, whose event the partition manager waits on (Qd5).
// Everything runs on the composition thread, except the token thread, which only reads what Start set first.

#include <windows.h>
#include <dxgi.h>

class CComposition;

namespace KernelFrame
{
// Starts the floor once per engine: the token manager's section and events, the token thread, the connection. False
// when it does not run (then never again in this process).
bool Start();

// The composition engine ended (ReleasePartitionManager, between the manager's Shutdown and its delete: its worker
// thread stopped, so no frame runs and nothing waits on the connection's event any more, and the manager still exists
// for the desktop composition, whose last reference the decoder may hold and drop here): closes what Start opened, and
// destroys the connection, as 10240's dwmcore does with its engine (CKernelTransport, 0x1800E1548). The next Start
// opens all of it again. A connection does not
// outlive the kernel shutdown that turning composition off, a display change or leaving the console brings: kept, it
// failed every later frame with STATUS_CONNECTION_DISCONNECTED (docs/win10-plan.md §6, 2026-11-27, Remote Desktop).
// Nothing when the floor does not run.
void Stop();

// The times BeginFrame passes on to the applications' frame statistics (10240 dwmcore
// CCrossThreadComposition::OnBeginComposition 0x1800219F0).
struct Timing
{
    UINT64 qpcVBlank;           // the last vblank before the frame
    UINT64 qpcFrameTime;        // when the frame is meant to be shown (DCOMPOSITION_FRAME_STATISTICS lastFrameTime)
    UINT rateNumerator;         // the composition rate; 0/0: 60/1, as 10240's without a scheduler
    UINT rateDenominator;
};

// The composition's own batches up to the one numbered sequence (CCrossThreadComposition::ProcessBatchesThrough).
typedef void (*OrderedBatches)(CComposition *pComposition, UINT64 sequence);

// The start of a composition pass: BeginFrame, the batches, the legacy tokens, the surface updates. pFrame is the
// scheduler's frame record, the key of the calls below; nullptr (no vblank scheduler): the frame ends at once, as one
// with nothing to present. A record that still has a kernel frame (the scheduler reused it) ends that one first.
// pComposition is the desktop composition the batches are decoded into; nullptr: they are not decoded. pfnOrdered, with
// pComposition, is called at each DWM batch header that carries a sequence number, with it.
void Begin(const void *pFrame, const Timing &timing, CComposition *pComposition, OrderedBatches pfnOrdered = nullptr);

// From any thread: puts the composition's batch numbered sequence (not 0) into the kernel's order, as a batch of our
// DWM channel whose 8 bytes are the number (DCompTargets::SubmitOrder). False when the frame does not run or the kernel
// refused: the batch then runs after the frame's kernel batches, as every other one.
bool SubmitOrder(UINT64 sequence);

// The frame's present was made (shown or occluded): ConfirmFrame, once. Its PARTITION_SYNCHRONIZE events that waited for
// the frame are set.
void Confirm(const void *pFrame);

// The displays showed the frame: RetireFrame with its present statistics (PresentCount, PresentRefreshCount,
// SyncRefreshCount, SyncQPCTime), confirmed first if it was not.
void Retire(const void *pFrame, const DXGI_FRAME_STATISTICS &stats);

// The frame will not be presented, or the scheduler flushed it: ConfirmFrame if it was not, then DiscardFrame.
void Discard(const void *pFrame);

// The token manager's "tokens ready" event and the connection's event, for the partition manager's wait; nullptr when
// the floor does not run. They stay KernelFrame's: the caller duplicates what it keeps.
HANDLE TokensReadyEvent();
HANDLE ConnectionEvent();

// Tests: ends the token thread, closes everything, forgets every frame and count (the bindings are replaced through
// Platform::SlotForTests).
void ResetForTests();
}
