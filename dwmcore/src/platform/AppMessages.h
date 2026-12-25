#pragma once

// PORT10: the applications' messages (docs/dcomp-plan.md D3, §8 decision 6). 10240's dwmcore tells a DirectComposition
// application what became of its animations through CoreMessaging: it opens a session (CoreUICreate) and hosts the
// conversation System\CompositionEngine on it (CMessageConversationHost); an application connects to the conversation
// (dcomp's CDevice::RegisterCallbackThread) and names it on its channel (CHANNEL_SETCALLBACKID, which the decoder hands
// to AttachClient). XAML ends its storyboards when told (D3 on the VM).
//
// 10240 keeps the session on its vblank scheduler's thread, which waits for work through the session's loop and runs
// the session's work after each pass (IMessageLoopExtensions::Wait, Run(4)). Ours has a thread of its own, with a Win32
// message loop: our composition thread is a GUI thread (win32k's system calls make it one), and on a GUI thread
// CoreMessaging posts its work to a window of its own on that thread (its UserAdapter), which only the thread's message
// loop dispatches. Our composition thread has none: the session's wait never blocked (VM run d3f), and nothing it sent
// reached the applications (d3g, d3h: dcomp's receiving end in ShellExperienceHost was never called). The messaging
// thread is the kind of thread CoreMessaging serves on the applications' side, a UI thread. The composition thread
// queues the attaches and the messages; the messaging thread runs them in order.
//
// A build without the bindings (Windows 7) has no messaging thread, and every call does nothing.

#include <windows.h>

namespace AppMessages
{
// The messaging thread, with the start and the end of the vblank scheduler's loop (10240's
// CPartitionVerticalBlankScheduler::Run 0x180093840 creates the session there, its composition the conversation).
void Start();
void Stop();

// CHANNEL_SETCALLBACKID (10240: 32-bit conversation id) or CHANNEL_SETCONNECTIONID (19041: 64-bit connection id, which
// AttachClient resolves to a 32-bit conversation id): an application's conversation, with the process that connected it.
void AttachClient(UINT64 conversation, UINT processId);

// CoreUICallSend, to an item (the callback id) of an application's conversation (keyed by the value passed to AttachClient).
void SendTimeEvent(UINT64 conversation, UINT callbackId, UINT value0, UINT value1);
void SendHandoffValue(UINT64 conversation, UINT callbackId, float value);
// D7e4: an expression's state change (an event, a value of kind 0-5: a scalar, a vector2-4, a 3x2 or 4x4 matrix), a
// visual's property change (a property, a value of kind 1, a vector2, or 2, a vector3); cValue floats.
void SendStateChange(UINT64 conversation, UINT callbackId, int event, UINT kind, const float *pValue, UINT cValue);
void SendPropertyChange(UINT64 conversation, UINT callbackId, UINT property, UINT kind, const float *pValue, UINT cValue);

// 19041: an interaction tracker's state or values (MilInteractionTrackerCallback): 12 floats, MilInteractionTrackerValues',
// or nullptr; flags: 1 its position rests, 2 its scale does, 4 an impulse.
void SendTrackerChange(UINT64 conversation, UINT callbackId, UINT kind, int requestId, const float *pValues, UINT flags);

struct Counts
{
    UINT64 attached, refused, timeEvents, handoffValues, stateChanges, propertyChanges, trackerChanges, failed;
};
const Counts &GetCounts();
void LogCounts();
}
