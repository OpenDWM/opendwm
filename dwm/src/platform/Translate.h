#pragma once

// PORT10: the K1/K6 message translator (docs/win10-plan.md §2 "K1 decision", Phase 3; the tables are in §6).
//
// From Windows 10 on, win32k's kernel stream and dwmapi's requests arrive on the DWM's one port in that build's form:
// renumbered ids, grown payloads, new message types. The translator rewrites each message, in place, into the Win7
// form that the unchanged CSessionPort, dwmredir and udwm expect, or tells the caller to drop or answer it.
//
// The engine (Translate.cpp) knows no build. A build is a table, platform/Messages<build>.inl: one row per message of
// that build and its composition-attribute map, pinned by that build's binaries (dwmredir's Process*Lpc, udwm's
// Process*DwmMessage, win32k's DwmAsync*/DwmSync* senders, dwmapi's senders) and checked against tapes recorded from its
// genuine DWM (tools/win10/tape10/). Translate.cpp lists each table with the builds it covers. A build without a table
// gets none: every message is then unknown (async ones dropped, sync ones answered), so no sender blocks, but no window
// reaches the stack either.
//
// Two things the stack hears in its own words, because Windows 7 has no message for them (section 6, "desktops"):
//   - Desktops. Later builds compose every desktop of the window station and name the one to show by its id. The
//     engine remembers each desktop's window (State) and turns the switch into OpenDWM's c_idDesktopSwitch, which
//     names that window; dwmredir then shows that desktop's windows only, as Windows 7's win32k did by itself.
//     Each desktop has its own shell window too, and the kernel names every desktop's. Windows 7's stack knows one:
//     it hears the shown desktop's, when that window changes and when another desktop is shown (ShellWindowStale).
//   - The user's settings. The DWM now starts before sign-in, and winlogon tells it when the user's settings are in
//     force. That becomes Windows 7's own settings-change message, as if this process had sent it.
//
// Pure functions on a byte buffer and a State: no OS calls, so the offline tests run the same code that the receive
// shim runs.

#include <windows.h>

namespace Translate
{
// The port's maximum message: a 0x28-byte PORT_MESSAGE header and its data (NtCreateWaitablePort(..., 0x200, ...)).
const ULONG c_cbMaxMessage = 0x200;
const ULONG c_cbHeader = 0x28;

enum Action
{
    ActionPass = 0,         // not in a later build's form (connection, disconnect, our own process's message): unchanged
    ActionTranslated = 1,   // rewritten in place into the Win7 form: dispatch it
    ActionDrop = 2,         // async with no Win7 counterpart: do not dispatch
    ActionAnswer = 3,       // sync with no Win7 counterpart: send *pReply (built from the request), do not dispatch
    ActionAnswerThenDispatch = 4,   // sync here, async on Win7: send *pReply now, then dispatch the rewritten datagram
};

// What Inbound remembers about a rewritten sync request, for Outbound.
struct SyncState
{
    UINT idOriginal;        // the id in the build's form
    UINT idTranslated;      // the Win7 id it was given
};

// OpenDWM's desktop switch (dwmredir/src/RedirectionCommands.h, MILCMD_OPENDWM_DESKTOPSWITCH: the id, the build's
// flags, the desktop's window; 16 bytes). As a user datagram it follows the 8-byte id and HRESULT.
const UINT c_idDesktopSwitch = 0x4F000010;

// OpenDWM's "cloaked" window attribute (dwmredir/src/RedirectionCommands.h, c_uOpenDwmAttributeCloaked): what a
// build's cloak attribute becomes in its attribute map.
const BYTE c_attributeCloaked = 0x4F;

// OpenDWM's accent policy attribute (docs/accent-plan.md §5 decision 2): what a build's accent policy (16 bytes, unchanged)
// becomes in its attribute map.
const BYTE c_attributeAccentPolicy = 0x50;

// In an attribute map: the build's attribute has no counterpart, and is dropped as one past the map's end is.
const BYTE c_attributeNone = 0xFF;

// What the engine remembers between messages: each desktop's window, and the desktop the stack was last told to show.
struct State
{
    struct Desktop
    {
        ULONGLONG id;           // the kernel's desktop id; 0: a free slot
        ULONGLONG hwnd;         // its desktop window; 0: not announced yet
        ULONGLONG hwndShell;    // its shell window; 0: none
    };
    Desktop rgDesktops[16];
    ULONGLONG idShown;          // 0: the stack has not been told yet
    ULONGLONG hwndShellTold;    // the shell window the stack last heard of
    bool fShellTold;            // false: it has heard of none yet
    bool fShellInFlight;        // a ShellWindowStale message is on its way to the stack (Injected)
    UINT dpiSystem;             // the caller's to set: the system DPI (10240's window DPI message); 0: 96
};

// The window of a desktop the kernel has announced, or 0.
ULONGLONG DesktopWindow(const State &state, ULONGLONG idDesktop);

// One build's table (Translate.cpp).
struct Table;

// Whether the stack's shell window is not the shown desktop's (another desktop was shown, or the shown one became
// known). If so, writes the Win7 kernel message that says so (the id first; *pcb its DataLength, at most
// c_cbMaxMessage - c_cbHeader bytes): the caller sends it to its own port, so that it is dispatched in order with the
// kernel's, and hands it to Injected when it arrives. False while one is on its way, while no desktop is shown, and
// for a table whose build does not name a desktop with its shell window.
bool ShellWindowStale(const Table *pTable, State *pState, BYTE *pData, USHORT *pcb);

// A message of this process's own that arrived as a kernel datagram (pMsg: header and Win7 data). ActionPass:
// dispatch it. ActionDrop: a ShellWindowStale message that the kernel's own messages have overtaken (the shown
// desktop or its shell window changed while it was queued); ShellWindowStale then says what the stack lacks now.
Action Injected(const Table *pTable, const BYTE *pMsg, State *pState);

// The table of a build, or nullptr: Windows 7, whose stream is already the Win7 form, and every build without one.
const Table *TableForBuild(DWORD build);

// pTable: the running build's (nullptr: every message is unknown).
// pMsg: the message as received (header + data, at most c_cbMaxMessage bytes, the buffer at least that large).
// pidSelf: this process; its own messages are already in Win7 form.
// pReply: a buffer of c_cbMaxMessage bytes, filled for ActionAnswer / ActionAnswerThenDispatch.
// pSync: filled for an ActionTranslated sync request, for Outbound.
// pState: the caller's, zeroed at first, the same one for every message of a port.
Action Inbound(const Table *pTable, BYTE *pMsg, DWORD pidSelf, BYTE *pReply, SyncState *pSync, State *pState);

// What a message, as received, says about the user's settings keys (platform/UserKeys.h): winlogon hands the DWM the
// signed-in user's two keys at sign-in, as handle values of the process it started, and has them closed at sign-out.
// To be asked before Inbound, which rewrites the message.
enum UserKeysChange
{
    UserKeysUnchanged = 0,  // any other message
    UserKeysHandedOver = 1, // *phkeyPreferences and *phkeyPolicies (either may be 0); the sender is the message's
    UserKeysClosed = 2,     // sign-out: close them before the message is answered
};
UserKeysChange UserKeysOf(const Table *pTable, const BYTE *pMsg, DWORD pidSelf, ULONGLONG *phkeyPreferences,
                          ULONGLONG *phkeyPolicies);

// A kernel message, as received, that carries a handle the kernel opened in this process for a feature the stack does
// not have (an OpDropHandle row: 19041's DirectComposition and DX swap chain messages until their phases,
// docs/win10-19041-plan.md; 10240's table has none since its DxBindSwapChain is translated, docs/win10-plan.md §4
// "Windowed DX content on 10240"): the handle, which the caller closes once Inbound has dropped the message, so that
// none leaks. 0 for any other message. To be asked before Inbound.
ULONGLONG HandleToClose(const Table *pTable, const BYTE *pMsg);

// A kernel message, as received, that gives this process a GDI region (an OpDropRegion row, or an OpVisRgn row with a
// region offset: 19041's UpdateLargeVisRgn, whose region win32k made this process's): the region, which the caller
// deletes once Inbound has handled the message (dropped or translated, since Windows 7's ChildClipRgnChange does not
// carry it), so that none leaks. 0 for any other message. To be asked before Inbound.
ULONGLONG RegionToDelete(const Table *pTable, const BYTE *pMsg);

// A kernel sprite message, as received, that carries a resize DirectComposition::SynchronizationObject handle opened
// in this process (an OpSprite row with a sync-handle offset: 19041's UpdateSprite +188): returns the handle (0 if
// none) and writes the sprite handle (+4) to *phsprite. To be asked before Inbound, which truncates the tail.
ULONGLONG ResizeSyncOf(const Table *pTable, const BYTE *pMsg, ULONGLONG *phsprite);

// Turns the Win7 reply to a rewritten sync request back into the build's form, in place: the original id where the
// reply still carries the Win7 one.
void Outbound(BYTE *pReply, const SyncState &sync);

// For reports and tests: how a (kernel?, sync?, id) is handled, and the Win7 id it is dispatched as (0 if none).
Action Classify(const Table *pTable, bool fKernel, bool fSync, UINT id, UINT *pidWin7);

// A kernel composition attribute (WCA_*) of the table's build in Windows 7's numbering; false for one Windows 7 does
// not have.
bool MapAttribute(const Table *pTable, UINT attribute, UINT *pAttributeWin7);

// Whether the table has a row for this message, with this DataLength (an unknown message is dropped or answered by
// the defaults, which is safe but means the table missed something).
bool IsKnown(const Table *pTable, bool fKernel, bool fSync, UINT id, USHORT cb);

// The PORT_MESSAGE fields the translator uses.
inline USHORT DataLength(const BYTE *pMsg) { return *(const USHORT *)pMsg; }
inline USHORT LpcType(const BYTE *pMsg) { return *(const USHORT *)(pMsg + 4); }
inline bool IsKernel(const BYTE *pMsg) { return (LpcType(pMsg) & 0x8000) != 0; }
inline UINT MessageIdOf(const BYTE *pMsg) { return *(const UINT *)(pMsg + c_cbHeader); }
}
