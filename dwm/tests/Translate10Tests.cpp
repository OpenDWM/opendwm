// PORT10: the message translator (src/platform/Translate.h, docs/win10-plan.md Phase 3) with 10240's table. Synthetic
// messages in 10240's form; the recorded tapes are dwm_translate10's job (Translate10.cpp).

#include <windows.h>
#include <string.h>

#include "Test.h"

#include "FakeDwm.h"
#include "LpcTypes.h"
#include "platform/MessageView.h"
#include "platform/Platform.h"
#include "platform/Translate.h"

using namespace Translate;

namespace
{
const DWORD c_pidSelf = 0x1234;
const DWORD c_pidClient = 0x5678;

struct Msg
{
    BYTE rgb[Translate::c_cbMaxMessage];
    BYTE *Data() { return rgb + c_cbHeader; }
    UINT &Dword(UINT off) { return *(UINT *)(Data() + off); }
    UINT64 &Qword(UINT off) { return *(UINT64 *)(Data() + off); }
    USHORT Length() const { return DataLength(rgb); }
    USHORT Total() const { return ((const USHORT *)rgb)[1]; }
};

Msg Make(bool fKernel, bool fSync, UINT id, USHORT cb, DWORD pid = c_pidClient)
{
    Msg m;
    memset(&m, 0, sizeof(m));
    ((USHORT *)m.rgb)[0] = cb;
    ((USHORT *)m.rgb)[1] = (USHORT)(cb + c_cbHeader);
    ((USHORT *)m.rgb)[2] = (USHORT)((fKernel ? 0x8000 : 0) | (fSync ? 1 : 3));
    *(ULONG_PTR *)(m.rgb + 8) = fKernel ? 0 : pid;
    *(UINT *)(m.rgb + 0x18) = 0x777;     // MessageId: a reply must keep it
    m.Dword(0) = id;
    return m;
}

const Table *Table10240() { return TableForBuild(Platform::c_build10240); }
}

// The tables are chosen by build: Windows 7's stream needs none, 10240 has one, and a build without one gets none.
// Without a table every message is unknown, so nothing blocks: async ones are dropped, sync ones answered (a kernel
// request with its own message, a dwmapi request with E_NOTIMPL).
TEST(Translate_TableForBuild)
{
    CHECK(Table10240() != nullptr);
    CHECK(TableForBuild(Platform::c_buildWin7Rtm) == nullptr);
    CHECK(TableForBuild(Platform::c_buildWin7Sp1) == nullptr);
    CHECK(TableForBuild(10586) == nullptr);
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg childCreate = Make(true, false, 0x40000011, 100);
    CHECK_EQ(Inbound(nullptr, childCreate.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    CHECK_EQ(childCreate.Dword(0), 0x40000011u);
    Msg hitTest = Make(true, true, 0x40000019, 52);
    CHECK_EQ(Inbound(nullptr, hitTest.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x40000019u);
    Msg extend = Make(false, true, 0x4000001B, 36);
    CHECK_EQ(Inbound(nullptr, extend.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), (LONG)0x80004001);
    UINT attribute = 0;
    CHECK(!MapAttribute(nullptr, 2, &attribute));
}

// 10240 ChildCreate (0x11, 100 bytes) -> OpenDWM's ChildCreate 0x4F000023, 56 bytes: the first 48 bytes keep their
// offsets, +48 is fDpiAware = 1 (the window's scale comes with its DPI message), +52 the raw flags (ExStyle2; 0x400000: immersive).
TEST(Translate10240_ChildCreate)
{
    static const UINT c_rgFlags[] = {0x08200018u, 0x08200058u, 0x08600018u};
    for (UINT flags : c_rgFlags)
    {
        Msg m = Make(true, false, 0x40000011, 100);
        m.Qword(4) = 0x1002A;           // hwnd
        m.Qword(12) = 0x10010;          // parent
        m.Dword(20) = 0x96000000;       // style
        m.Dword(24) = 0x100;            // ex style
        m.Dword(28) = 10; m.Dword(32) = 20; m.Dword(36) = 300; m.Dword(40) = 400;
        m.Dword(44) = 0x8;              // class style
        memset(m.Data() + 48, 0xAB, 40); // WINDOWCOMPOSITIONINFO
        m.Qword(88) = 0x293B9EB000000004ull;
        m.Dword(96) = flags;
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), 0x4F000023u);
        CHECK_EQ(m.Length(), 56);
        CHECK_EQ(m.Total(), 56 + 0x28);
        CHECK_EQ(m.Qword(4), 0x1002Au);
        CHECK_EQ(m.Qword(12), 0x10010u);
        CHECK_EQ(m.Dword(20), 0x96000000u);
        CHECK_EQ(m.Dword(24), 0x100u);
        CHECK_EQ(m.Dword(28), 10u);
        CHECK_EQ(m.Dword(40), 400u);
        CHECK_EQ(m.Dword(44), 0x8u);
        CHECK_EQ(m.Dword(48), 1u);
        CHECK_EQ(m.Dword(52), flags);
        CHECK_EQ(m.Dword(56), 0u);      // the 10240 tail is cleared
        CHECK_EQ(m.Dword(96), 0u);
        CHECK_EQ(sync.idOriginal, 0u);
    }
}

// CreateSprite: tagMINIWINDOWINFO grew at its end, so the Win7 message is the first 84 bytes. ChildLink loses its ZBID,
// ShellWindowChange its desktop id.
TEST(Translate10240_Truncations)
{
    struct Case { UINT id10; USHORT cb10; UINT id7; USHORT cb7; } rg[] = {
        { 0x40000002, 96, 0x40000002, 84 },
        { 0x40000012, 32, 0x40000011, 28 },
        { 0x4000000D, 20, 0x4000000E, 12 },
    };
    for (const Case &c : rg)
    {
        Msg m = Make(true, false, c.id10, c.cb10);
        for (UINT off = 4; off + 4 <= c.cb10; off += 4)
            m.Dword(off) = 0x1000 + off;
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), c.id7);
        CHECK_EQ(m.Length(), c.cb7);
        for (UINT off = 4; off + 4 <= c.cb7; off += 4)
            CHECK_EQ(m.Dword(off), 0x1000 + off);
        CHECK_EQ(m.Dword(c.cb7), 0u);
    }
}

// Renumbered with the same layout, sync: Outbound gives the reply its 10240 id back.
TEST(Translate10240_SyncRenumberAndReply)
{
    Msg m = Make(true, true, 0x40000019, 52);  // HitTestQuery
    m.Qword(4) = 0x2003A;
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Dword(0), 0x40000017u);
    CHECK_EQ(m.Length(), 52);
    CHECK_EQ(sync.idOriginal, 0x40000019u);
    m.Dword(44) = 2;                            // udwm's answer
    Outbound(m.rgb, sync);
    CHECK_EQ(m.Dword(0), 0x40000019u);
    CHECK_EQ(m.Dword(44), 2u);
}

// 10240's DwmpActivateLivePreview (48 bytes) becomes Win7's 0x4000003D in the 32 bytes udwm takes (Peek): the fifth
// argument at +32 goes. The 40-byte form of 10240's 32-bit dwmapi is not translated: it is answered E_NOTIMPL.
TEST(Translate10240_ActivateLivePreview)
{
    // On the wire a user request follows the 8-byte id and HRESULT, and begins with the id again (CPortClient).
    Msg m = Make(false, true, 0x40000038, 8 + 48);
    m.Dword(8) = 0x40000038;
    m.Dword(8 + 4) = 1;                     // fActivate
    m.Qword(8 + 8) = 0x4005E;               // the window to show
    m.Qword(8 + 16) = 0x10010;              // the owner
    m.Dword(8 + 24) = 2;                    // trigger
    m.Dword(8 + 28) = 7;                    // the per-process sequence number
    memset(m.Data() + 8 + 32, 0xCD, 16);    // the fifth argument
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Dword(0), 0x4000003Du);
    CHECK_EQ(m.Length(), 8 + 32);           // dwmapi's DWM_ACTIVATE_LIVE_PREVIEW is 32 bytes
    CHECK_EQ(m.Total(), 8 + 32 + 0x28);
    CHECK_EQ(m.Dword(8 + 4), 1u);
    CHECK_EQ(m.Qword(8 + 8), 0x4005Eu);
    CHECK_EQ(m.Qword(8 + 16), 0x10010u);
    CHECK_EQ(m.Dword(8 + 24), 2u);
    CHECK_EQ(m.Dword(8 + 28), 7u);
    CHECK_EQ(m.Dword(8 + 32), 0u);          // the 10240 tail is cleared
    CHECK_EQ(m.Dword(8 + 44), 0u);
    CHECK_EQ(sync.idOriginal, 0x40000038u);
    Outbound(m.rgb, sync);
    CHECK_EQ(m.Dword(0), 0x40000038u);

    // The 32-bit dwmapi's request: 40 bytes with 4-byte handles.
    Msg wow64 = Make(false, true, 0x40000038, 8 + 40);
    CHECK_EQ(Inbound(Table10240(), wow64.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), (LONG)0x80004001);
}

// 10240's sync NotifyMinimizing is async on Win7: the sender gets its reply first, then udwm gets the datagram.
TEST(Translate10240_SyncToAsync)
{
    Msg m = Make(true, true, 0x40000001, 12);
    m.Qword(4) = 0x3004C;
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionAnswerThenDispatch);
    CHECK_EQ(DataLength(reply), 12);
    CHECK_EQ(*(UINT *)(reply + 0x18), 0x777u);  // the request's MessageId
    CHECK_EQ(LpcType(m.rgb), 0x8003);           // a kernel datagram now
    CHECK_EQ(m.Dword(0), 0x40000001u);
    CHECK_EQ(m.Qword(4), 0x3004Cu);
}

// Nothing blocks: an unknown kernel request gets its own message back, and an unknown user request E_NOTIMPL.
TEST(Translate10240_SyncAnswers)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg k = Make(true, true, 0x400000F0, 8);
    CHECK_EQ(Inbound(Table10240(), k.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(DataLength(reply), 8);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x400000F0u);

    Msg u = Make(false, true, 0x40000041, 24);  // DwmpRenderFlick: no Win7 or OpenDWM counterpart
    CHECK_EQ(Inbound(Table10240(), u.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(DataLength(reply), 8);
    CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), (LONG)0x80004001);
    CHECK_EQ(*(UINT *)(reply + 0x18), 0x777u);
}

// CaptureSurfaceBits (Print Screen's capture): a read of the screen becomes Windows 7's 32-byte request, x, y, cx, cy,
// format and the driver's 64-bit value after the id, and its reply goes back unchanged. A window's capture has no Win7
// counterpart and is answered with a failed 0x80000007 reply.
TEST(Translate10240_CaptureBits)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg m = Make(true, true, 0x80000006, 52);
    m.Qword(4) = 0x3FF0000000000000ull;     // the scale, 1.0
    m.Dword(12) = (UINT)-1920;              // x: a monitor left of the primary
    m.Dword(16) = 20;
    m.Dword(20) = 300;
    m.Dword(24) = 200;
    m.Dword(28) = 0;                        // the format: B8G8R8X8, dwmredir's default
    m.Qword(32) = 0x123456789ABull;         // the driver's value
    m.Dword(48) = 0;                        // flags
    CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Length(), 32);
    CHECK_EQ(m.Total(), 32 + c_cbHeader);
    CHECK_EQ(m.Dword(0), 0x80000006u);
    CHECK_EQ(m.Dword(4), (UINT)-1920);
    CHECK_EQ(m.Dword(8), 20u);
    CHECK_EQ(m.Dword(12), 300u);
    CHECK_EQ(m.Dword(16), 200u);
    CHECK_EQ(m.Dword(20), 0u);
    CHECK_EQ(m.Qword(24), 0x123456789ABull);
    for (UINT off = 32; off < 52; off += 4)
        CHECK_EQ(m.Dword(off), 0u);         // nothing of 10240's form left behind
    CHECK_EQ(*(UINT *)(m.rgb + 0x18), 0x777u);
    CHECK_EQ(sync.idOriginal, 0u);

    // dwmredir's reply, built over the request (dwmredir/src/Exports.cpp), reaches the kernel as it is.
    ((USHORT *)m.rgb)[0] = 20;
    ((USHORT *)m.rgb)[1] = 20 + c_cbHeader;
    m.Dword(0) = 0x80000007;
    m.Dword(4) = 0;
    m.Dword(8) = 87;
    *(UINT64 *)(m.Data() + 12) = 0x5A4;
    Outbound(m.rgb, sync);
    CHECK_EQ(m.Dword(0), 0x80000007u);
    CHECK_EQ(*(UINT64 *)(m.Data() + 12), 0x5A4ull);

    UINT idWin7 = 0;
    CHECK_EQ(Classify(Table10240(), true, true, 0x80000006, &idWin7), ActionTranslated);
    CHECK_EQ(idWin7, 0x80000006u);

    Msg w = Make(true, true, 0x80000006, 52);
    w.Qword(4) = 0x3FF0000000000000ull;
    w.Dword(20) = 300;
    w.Dword(24) = 200;
    w.Qword(40) = 0x10170;                  // PrintWindow's window
    w.Dword(48) = 2;                        // PW_RENDERFULLCONTENT
    CHECK_EQ(Inbound(Table10240(), w.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(DataLength(reply), 20);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x80000007u);
    CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), (LONG)0x80004001);
    CHECK_EQ(*(UINT64 *)(reply + c_cbHeader + 12), 0ull);
    CHECK_EQ(*(UINT *)(reply + 0x18), 0x777u);
}

// The ghosts' messages (win32kfull's hung window monitor): GhostChange, and SignalGhost as a datagram or, for a crashed
// window, a request. Each is Windows 7's with another id; another size is dropped.
TEST(Translate10240_Ghosts)
{
    struct Case { UINT id; bool fSync; USHORT cb; UINT idWin7; } c_rg[] = {
        { 0x40000032, false, 20, 0x40000034 },  // GhostChange
        { 0x40000034, false, 40, 0x40000036 },  // SignalGhost
        { 0x40000034, true, 40, 0x40000036 },   // SignalGhost: a crashed window
    };
    for (const Case &c : c_rg)
    {
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        Msg m = Make(true, c.fSync, c.id, c.cb);
        for (UINT off = 4; off < c.cb; off += 4)
            m.Dword(off) = 0x1000 + off;
        CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), c.idWin7);
        CHECK_EQ(m.Length(), c.cb);
        for (UINT off = 4; off < c.cb; off += 4)
            CHECK_EQ(m.Dword(off), 0x1000 + off);
        if (c.fSync)
        {
            Outbound(m.rgb, sync);
            CHECK_EQ(m.Dword(0), c.id);
        }
    }
    CHECK(!IsKnown(Table10240(), true, false, 0x40000034, 44));
}

// Drops: 10240-only notifications, and 0x40000046, which on Win7 is dwm.exe's fatal OnTriggeredInfoNotification.
// A known id with an unknown size is dropped too, never passed on with the wrong layout.
TEST(Translate10240_Drops)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    static const UINT c_rgIds[] = {0x40000046u, 0x4000000Eu, 0x40000010u, 0x40000044u, 0x40000053u, 0x400000F0u};
    for (UINT id : c_rgIds)
    {
        Msg m = Make(true, false, id, id == 0x40000046 ? 4 : 12);
        CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    }
    Msg m = Make(true, false, 0x40000011, 52);   // a ChildCreate of Win7's size from a 10240 kernel: unknown
    CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    CHECK(!IsKnown(Table10240(), true, false, 0x40000011, 52));
    CHECK(IsKnown(Table10240(), true, false, 0x40000011, 100));
}

// 10240's NotifySpriteDPIChange (0x40000053, 40 bytes) -> OpenDWM's window DPI 0x4F000026: the scale and the frame's DPI
// as 10240's udwm derives them from the awareness, the monitor's DPI and the system's; the origins as they are.
TEST(Translate10240_WindowDpi)
{
    static const struct
    {
        UINT awareness, dpiMonitor, fNonClientScaling, dpiSystem;
        double scale;
        UINT dpiFrame, dpiWindow;
    } c_rg[] = {
        { 0, 144, 0,   0, 1.5,         144,  96 },      // unaware; the system DPI not known: 96
        { 0, 144, 0, 120, 1.5,         144,  96 },
        { 1, 144, 0, 120, 1.2,         144, 120 },      // system aware
        { 1,  96, 0, 192, 0.5,          96, 192 },
        { 2, 144, 0, 120, 1.0,         120,   0 },      // per-monitor: the frame at the system DPI
        { 2, 144, 1, 120, 1.0,         144,   0 },      // with non-client scaling
    };
    for (const auto &c : c_rg)
    {
        Msg m = Make(true, false, 0x40000053, 40);
        m.Qword(4) = 0x12345678ull;
        m.Dword(12) = c.awareness;
        m.Dword(16) = c.dpiMonitor;
        m.Dword(20) = 1280; m.Dword(24) = 11; m.Dword(28) = 1920; m.Dword(32) = 22;
        m.Dword(36) = c.fNonClientScaling;
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        state.dpiSystem = c.dpiSystem;
        CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), 0x4F000026u);
        CHECK_EQ(m.Length(), 48);
        CHECK_EQ(m.Qword(4), 0x12345678ull);
        double scale;
        memcpy(&scale, m.Data() + 12, sizeof(scale));
        CHECK(scale == c.scale);
        CHECK_EQ(m.Dword(20), c.dpiFrame);
        CHECK_EQ(m.Dword(24), 1280u);
        CHECK_EQ(m.Dword(28), 11u);
        CHECK_EQ(m.Dword(32), 1920u);
        CHECK_EQ(m.Dword(36), 22u);
        CHECK_EQ(m.Dword(40), c.dpiWindow);
        CHECK_EQ(m.Dword(44), 0u);
    }
}

// 10240's display mode change (0x40000036, the id alone) is Windows 7's 0x4000003A, which runs dwm.exe's OnDisplayChange.
// Only the kernel's: a process's message with that id stays unknown. The session-connected notification (0x40000031) has
// no Windows 7 counterpart and stays dropped.
TEST(Translate10240_DisplayModeChange)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg change = Make(true, false, 0x40000036, 4);
    CHECK_EQ(Inbound(Table10240(), change.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(change.Dword(0), 0x4000003Au);
    CHECK_EQ(change.Length(), 4);
    CHECK(IsKernel(change.rgb));
    Msg user = Make(false, false, 0x40000036, 4);
    CHECK_EQ(Inbound(Table10240(), user.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    Msg connected = Make(true, false, 0x40000031, 4);
    CHECK_EQ(Inbound(Table10240(), connected.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
}

// DComp (docs/dcomp-plan.md §3, D2f, D5a, D5b): CreateDCompositionHwndTarget, RegisterSharedThumbnailVisual and
// RegisterSharedVirtualDesktopVisual carry a handle of this process (at +0x10, at +81, unaligned, and at +20). They become
// OpenDWM's 0x4F000011, 0x4F000013 and 0x4F000015, each with its handle (the stack closes it), and the target's
// destruction 0x4F000012. 10240's table drops none of them, so HandleToClose names no handle for any message.
TEST(Translate10240_DCompHandles)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg target = Make(true, false, 0x40000044, 24);
    target.Qword(4) = 0x10170;              // hwnd
    target.Dword(0xC) = 1;                  // topmost
    target.Qword(0x10) = 0x2E0;
    CHECK_EQ(HandleToClose(Table10240(), target.rgb), 0ull);
    CHECK_EQ(Inbound(Table10240(), target.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(target.Dword(0), 0x4F000011u);
    CHECK_EQ(target.Qword(4), 0x10170ull);
    CHECK_EQ(target.Dword(0xC), 1u);
    CHECK_EQ(target.Qword(0x10), 0x2E0ull);
    Msg destroyTarget = Make(true, false, 0x40000045, 16);
    CHECK_EQ(Inbound(Table10240(), destroyTarget.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(destroyTarget.Dword(0), 0x4F000012u);

    Msg thumbnail = Make(true, false, 0x40000050, 89);
    const ULONGLONG hThumbnail = 0x388;
    memcpy(thumbnail.Data() + 81, &hThumbnail, sizeof(hThumbnail));
    CHECK_EQ(HandleToClose(Table10240(), thumbnail.rgb), 0ull);
    CHECK_EQ(Inbound(Table10240(), thumbnail.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(thumbnail.Dword(0), 0x4F000013u);
    CHECK_EQ(thumbnail.Length(), 89);
    ULONGLONG hTranslated = 0;
    memcpy(&hTranslated, thumbnail.Data() + 81, sizeof(hTranslated));
    CHECK_EQ(hTranslated, 0x388ull);

    Msg desktop = Make(true, false, 0x40000051, 28);
    desktop.Qword(4) = 0x30260;
    desktop.Qword(20) = 0x38C;
    CHECK_EQ(HandleToClose(Table10240(), desktop.rgb), 0ull);
    CHECK_EQ(Inbound(Table10240(), desktop.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(desktop.Dword(0), 0x4F000015u);
    CHECK_EQ(desktop.Length(), 28);
    CHECK_EQ(desktop.Qword(4), 0x30260ull);
    CHECK_EQ(desktop.Qword(20), 0x38Cull);

    Msg destroy = Make(true, false, 0x40000045, 16);
    CHECK_EQ(HandleToClose(Table10240(), destroy.rgb), 0ull);
    Msg shortTarget = Make(true, false, 0x40000044, 16);
    shortTarget.Qword(8) = 0x2E0;
    CHECK_EQ(HandleToClose(Table10240(), shortTarget.rgb), 0ull);
    Msg syncTarget = Make(true, true, 0x40000044, 24);
    syncTarget.Qword(0x10) = 0x2E0;
    CHECK_EQ(HandleToClose(Table10240(), syncTarget.rgb), 0ull);
    Msg userTarget = Make(false, false, 0x40000044, 24);
    userTarget.Qword(0x10) = 0x2E0;
    CHECK_EQ(HandleToClose(Table10240(), userTarget.rgb), 0ull);
    CHECK_EQ(HandleToClose(nullptr, target.rgb), 0ull);
    UINT idWin7 = 1;
    CHECK_EQ(Classify(Table10240(), true, false, 0x40000051, &idWin7), ActionTranslated);
    CHECK_EQ(idWin7, 0x4F000015u);
}

// DxBindSwapChain {hwnd +4, handle +12}: 10240's handle is a composition surface's, opened in this process
// (docs/win10-plan.md §4, "Windowed DX content on 10240"). It becomes OpenDWM's 0x4F000019 in the same layout, the
// handle passed on for the stack to close: HandleToClose names none. Another size is dropped.
TEST(Translate10240_DxBindSwapChain)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg bind = Make(true, false, 0x4000003A, 20);
    bind.Qword(4) = 0x20316;
    bind.Qword(12) = 0x3A4;
    CHECK_EQ(HandleToClose(Table10240(), bind.rgb), 0ull);
    CHECK_EQ(Inbound(Table10240(), bind.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(bind.Dword(0), 0x4F000019u);
    CHECK_EQ(bind.Length(), 20);
    CHECK_EQ(bind.Qword(4), 0x20316ull);
    CHECK_EQ(bind.Qword(12), 0x3A4ull);
    Msg longer = Make(true, false, 0x4000003A, 28);
    CHECK_EQ(Inbound(Table10240(), longer.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
}

// D5 (docs/dcomp-plan.md): 10240's dwmapi asks a window's thumbnail size (0x40000023, D5a) and updates a virtual
// desktop thumbnail (0x40000052, D5b); both become OpenDWM 1.1's requests in the same layouts, and the reply carries
// 10240's id again. The sizes of 10240's 32-bit dwmapi are answered E_NOTIMPL.
TEST(Translate10240_SharedVisualRequests)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg size = Make(false, true, 0x40000023, 8 + 24);
    size.Dword(8) = 0x40000023;
    size.Qword(12) = 0x10220;
    size.Dword(20) = 1;
    CHECK_EQ(Inbound(Table10240(), size.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(size.Dword(0), 0x4F000014u);
    CHECK_EQ(size.Length(), 32);
    CHECK_EQ(size.Qword(12), 0x10220ull);
    CHECK_EQ(size.Dword(20), 1u);
    size.Dword(24) = 482;                   // udwm's answer
    size.Dword(28) = 192;
    Outbound(size.rgb, sync);
    CHECK_EQ(size.Dword(0), 0x40000023u);
    CHECK_EQ(size.Dword(24), 482u);
    CHECK_EQ(size.Dword(28), 192u);

    Msg size32 = Make(false, true, 0x40000023, 8 + 20);
    CHECK_EQ(Inbound(Table10240(), size32.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader + 4), (UINT)E_NOTIMPL);

    Msg update = Make(false, true, 0x40000052, 8 + 52);
    update.Dword(8) = 0x40000052;
    update.Dword(20) = 2;                   // included windows
    CHECK_EQ(Inbound(Table10240(), update.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(update.Dword(0), 0x4F000016u);
    CHECK_EQ(update.Length(), 60);
    CHECK_EQ(update.Dword(20), 2u);
    Outbound(update.rgb, sync);
    CHECK_EQ(update.Dword(0), 0x40000052u);
}

// docs/accent-plan.md section 3, flag 0x200: 10240's dwmapi clips a window's accent to a rectangle (0x4000006C, the
// taskbar thumbnails); it becomes OpenDWM 1.3's request in the same layout, and the reply carries 10240's id again. The
// size of 10240's 32-bit dwmapi is answered E_NOTIMPL.
TEST(Translate10240_AccentBlurRect)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg rect = Make(false, true, 0x4000006C, 8 + 28);
    rect.Dword(8) = 0x4000006C;
    rect.Qword(12) = 0x1010A;               // the window
    rect.Dword(20) = 545;                   // left, top, right, bottom
    rect.Dword(24) = 48;
    rect.Dword(28) = 681;
    rect.Dword(32) = 190;
    CHECK_EQ(Inbound(Table10240(), rect.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(rect.Dword(0), 0x4F00001Bu);
    CHECK_EQ(rect.Length(), 36);
    CHECK_EQ(rect.Qword(12), 0x1010Aull);
    CHECK_EQ(rect.Dword(20), 545u);
    CHECK_EQ(rect.Dword(32), 190u);
    Outbound(rect.rgb, sync);
    CHECK_EQ(rect.Dword(0), 0x4000006Cu);

    Msg rect32 = Make(false, true, 0x4000006C, 8 + 24);
    CHECK_EQ(Inbound(Table10240(), rect32.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader + 4), (UINT)E_NOTIMPL);
}

// docs/dwmapi-stubs-plan.md section 3.2: the transitions. 10240's dwmapi begins a storyboard (0x40000047, sync) and ends
// it (0x40000048, a datagram); they become OpenDWM 1.4's messages in the same layouts, and the begin's reply carries
// 10240's id again. The kernel's transition target of a window (0x4000002B, 96 bytes) becomes OpenDWM's 0x4F00001E in
// the same layout; another size is dropped.
TEST(Translate10240_Transitions)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg begin = Make(false, true, 0x40000047, 8 + 48);
    begin.Dword(8) = 0x40000047;
    begin.Dword(12) = 86;                   // the storyboard
    begin.Dword(16) = 0x12345678;           // its GUID
    CHECK_EQ(Inbound(Table10240(), begin.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(begin.Dword(0), 0x4F00001Cu);
    CHECK_EQ(begin.Length(), 56);
    CHECK_EQ(begin.Dword(12), 86u);
    CHECK_EQ(begin.Dword(16), 0x12345678u);
    Outbound(begin.rgb, sync);
    CHECK_EQ(begin.Dword(0), 0x40000047u);

    Msg end = Make(false, false, 0x40000048, 8 + 8);
    end.Dword(8) = 0x40000048;
    end.Dword(12) = 86;
    CHECK_EQ(Inbound(Table10240(), end.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(end.Dword(0), 0x4F00001Du);
    CHECK_EQ(end.Length(), 16);
    CHECK_EQ(end.Dword(12), 86u);

    Msg target = Make(true, false, 0x4000002B, 96);
    target.Qword(4) = 0x1010A;
    target.Dword(12) = 0x1000002A;
    target.Dword(16 + 16) = 1520;           // the second rectangle's left
    CHECK_EQ(Inbound(Table10240(), target.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(target.Dword(0), 0x4F00001Eu);
    CHECK_EQ(target.Length(), 96);
    CHECK_EQ(target.Qword(4), 0x1010Aull);
    CHECK_EQ(target.Dword(12), 0x1000002Au);
    CHECK_EQ(target.Dword(32), 1520u);
    Msg shorter = Make(true, false, 0x4000002B, 92);
    CHECK_EQ(Inbound(Table10240(), shorter.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
}

// Protocol 1.5 (docs/dwmapi-stubs-plan.md sections 3.2, 3.4): 10240's DwmpEnableDDASupport, DwmpTransitionBitmap and
// DwmpSetImmersiveIconic's colour are requests renamed to OpenDWM's ids in the same layout, the reply's id restored;
// DwmpSetImmersiveIconicNotifyWindow a renamed datagram.
TEST(Translate10240_ShellRequests)
{
    struct Case { UINT id10; bool fSync; USHORT cb; UINT idOurs; } c_rg[] = {
        { 0x4000004A, true, 12, 0x4F00001F },
        { 0x40000069, true, 72, 0x4F000020 },
        { 0x40000055, true, 24, 0x4F000021 },
        { 0x40000054, false, 20, 0x4F000022 },
    };
    for (const Case &c : c_rg)
    {
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        Msg m = Make(false, c.fSync, c.id10, c.cb);
        m.Dword(8) = c.id10;
        for (UINT off = 12; off + 4 <= c.cb; off += 4)
            m.Dword(off) = 0x1000 + off;
        CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), c.idOurs);
        CHECK_EQ(m.Length(), c.cb);
        for (UINT off = 12; off + 4 <= c.cb; off += 4)
            CHECK_EQ(m.Dword(off), 0x1000 + off);
        if (c.fSync)
        {
            Outbound(m.rgb, sync);
            CHECK_EQ(m.Dword(0), c.id10);
        }
        Msg other = Make(false, c.fSync, c.id10, c.cb + 4);     // another size: not ours
        CHECK(Inbound(Table10240(), other.rgb, c_pidSelf, reply, &sync, &state) != ActionTranslated);
    }
}

// DwmpSetColorizationParameters: 10240's seven parameters, and Windows 7's flag after them, which udwm's size check wants.
TEST(Translate10240_SetColorization)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg m = Make(false, true, 0x40000028, 40);
    m.Dword(8) = 0x40000028;
    for (UINT off = 12; off < 40; off += 4)
        m.Dword(off) = 0x1000 + off;
    CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Dword(0), 0x40000027u);
    CHECK_EQ(m.Length(), 44);
    for (UINT off = 12; off < 40; off += 4)
        CHECK_EQ(m.Dword(off), 0x1000 + off);
    CHECK_EQ(m.Dword(40), 0u);
}

// The magnifier (docs/magnifier-plan.md §3): 10240's desktop id (+4 in the desktop-wide messages, +12 in the
// per-window ones) is cut, and everything after it moves to Windows 7's offsets.
TEST(Translate10240_MagnifierDesktopIdIsCut)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    const UINT64 c_idDesktop = 0x293B9EB000000004ull;

    Msg create = Make(true, false, 0x4000005E, 24);
    create.Qword(4) = 0x20316;
    create.Qword(12) = c_idDesktop;
    create.Dword(20) = 1;
    CHECK_EQ(Inbound(Table10240(), create.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(create.Dword(0), 0x40000047u);
    CHECK_EQ(create.Length(), 16);
    CHECK_EQ(create.Total(), 16 + 0x28);
    CHECK_EQ(create.Qword(4), 0x20316ull);
    CHECK_EQ(create.Dword(12), 1u);
    CHECK_EQ(create.Qword(16), 0ull);           // nothing of 10240's form is left after it

    Msg destroy = Make(true, false, 0x4000005F, 20);
    destroy.Qword(4) = 0x20316;
    destroy.Qword(12) = c_idDesktop;
    CHECK_EQ(Inbound(Table10240(), destroy.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(destroy.Dword(0), 0x40000048u);
    CHECK_EQ(destroy.Length(), 12);
    CHECK_EQ(destroy.Qword(4), 0x20316ull);
    CHECK_EQ(destroy.Qword(12), 0ull);

    Msg color = Make(true, false, 0x40000060, 120);
    color.Qword(4) = 0x20316;
    color.Qword(12) = c_idDesktop;
    for (UINT i = 0; i < 25; ++i)
        color.Dword(20 + 4 * i) = 0x100 + i;    // the 5x5 transform
    CHECK_EQ(Inbound(Table10240(), color.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(color.Dword(0), 0x40000049u);
    CHECK_EQ(color.Length(), 112);
    CHECK_EQ(color.Qword(4), 0x20316ull);
    CHECK_EQ(color.Dword(12), 0x100u);
    CHECK_EQ(color.Dword(108), 0x100u + 24);
    CHECK_EQ(color.Dword(112), 0u);

    Msg desktopColor = Make(true, false, 0x40000065, 112);
    desktopColor.Qword(4) = c_idDesktop;
    for (UINT i = 0; i < 25; ++i)
        desktopColor.Dword(12 + 4 * i) = 0x200 + i;
    CHECK_EQ(Inbound(Table10240(), desktopColor.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(desktopColor.Dword(0), 0x4000004Eu);
    CHECK_EQ(desktopColor.Length(), 104);
    CHECK_EQ(desktopColor.Dword(4), 0x200u);
    CHECK_EQ(desktopColor.Dword(100), 0x200u + 24);

    Msg transform = Make(true, false, 0x40000066, 28);
    transform.Qword(4) = c_idDesktop;
    double factor = 2.5;
    memcpy(transform.Data() + 12, &factor, sizeof(factor));
    transform.Dword(20) = 640;
    transform.Dword(24) = (UINT)-12;
    CHECK_EQ(Inbound(Table10240(), transform.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(transform.Dword(0), 0x4000004Fu);
    CHECK_EQ(transform.Length(), 20);
    double factorWin7 = 0;
    memcpy(&factorWin7, transform.Data() + 4, sizeof(factorWin7));
    CHECK(factorWin7 == 2.5);
    CHECK_EQ(transform.Dword(12), 640u);
    CHECK_EQ(transform.Dword(16), (UINT)-12);
    CHECK_EQ(transform.Qword(20), 0ull);

    // Another size is not 10240's message: handled as unknown (dropped).
    Msg odd = Make(true, false, 0x40000066, 20);
    CHECK_EQ(Inbound(Table10240(), odd.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);

    // The slicer (docs/magnifier-plan.md §8): OpenDWM's own message, the window and the parameters kept.
    Msg slicer = Make(true, false, 0x40000068, 44);
    slicer.Qword(4) = 0x20316;
    slicer.Qword(12) = c_idDesktop;
    static const UINT c_rgSlicer[] = { 100, 200, 164, 232, 12, 2 };   // left, top, right, bottom, slices, between
    for (UINT i = 0; i < ARRAYSIZE(c_rgSlicer); ++i)
        slicer.Dword(20 + 4 * i) = c_rgSlicer[i];
    CHECK_EQ(Inbound(Table10240(), slicer.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(slicer.Dword(0), 0x4F000017u);
    CHECK_EQ(slicer.Length(), 36);
    CHECK_EQ(slicer.Qword(4), 0x20316ull);
    for (UINT i = 0; i < ARRAYSIZE(c_rgSlicer); ++i)
        CHECK_EQ(slicer.Dword(12 + 4 * i), c_rgSlicer[i]);
    CHECK_EQ(slicer.Qword(36), 0ull);
    Msg slicerOdd = Make(true, false, 0x40000068, 40);
    CHECK_EQ(Inbound(Table10240(), slicerOdd.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
}

// The filter list keeps its layout; 10240's desktop id sits in Windows 7's 26th window slot, which is left empty.
TEST(Translate10240_MagnifierFilterList)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg list = Make(true, false, 0x40000061, 232);
    list.Qword(8) = 0x20316;
    list.Dword(16) = 2;
    list.Dword(20) = 1;
    list.Qword(24) = 0x10010;
    list.Qword(32) = 0x10020;
    list.Qword(40) = 0x10030;
    list.Qword(216) = 0x10F00;                  // the 25th window
    list.Qword(224) = 0x293B9EB000000004ull;    // the desktop id
    CHECK_EQ(Inbound(Table10240(), list.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(list.Dword(0), 0x4000004Au);
    CHECK_EQ(list.Length(), 232);
    CHECK_EQ(list.Qword(8), 0x20316ull);
    CHECK_EQ(list.Dword(16), 2u);
    CHECK_EQ(list.Dword(20), 1u);
    CHECK_EQ(list.Qword(24), 0x10010ull);
    CHECK_EQ(list.Qword(40), 0x10030ull);
    CHECK_EQ(list.Qword(216), 0x10F00ull);
    CHECK_EQ(list.Qword(224), 0ull);
}

// The shared textures: 10240's entries of 32 bytes become Windows 7's of 24 ({handle, LUID, HMONITOR} keep their
// order), the count is clamped to the 6 the message holds, and the desktop id goes. A list with a stereo eye's texture
// (10240's DWORD at +24 of an entry) is dropped.
TEST(Translate10240_MagnifierTextures)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    static const UINT c_rgCounts[] = {2u, 9u};
    for (UINT cTextures : c_rgCounts)
    {
        Msg textures = Make(true, false, 0x40000062, 232);
        textures.Qword(8) = 0x20316;
        textures.Dword(16) = cTextures;
        textures.Dword(20) = 87;                // DXGI_FORMAT_B8G8R8A8_UNORM
        textures.Dword(24) = 1718;
        textures.Dword(28) = 929;
        for (UINT i = 0; i < 6; ++i)
        {
            textures.Qword(32 + 32 * i) = 0xC0000100 + i;    // shared handle
            textures.Qword(40 + 32 * i) = 0x8A10 + i;        // adapter LUID
            textures.Qword(48 + 32 * i) = 0x10001 + i;       // HMONITOR
        }
        textures.Qword(224) = 0x293B9EB000000004ull;
        CHECK_EQ(Inbound(Table10240(), textures.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(textures.Dword(0), 0x4000004Bu);
        CHECK_EQ(textures.Length(), 224);
        CHECK_EQ(textures.Qword(8), 0x20316ull);
        UINT cWin7 = cTextures < 6 ? cTextures : 6;
        CHECK_EQ(textures.Dword(16), cWin7);
        CHECK_EQ(textures.Dword(20), 87u);
        CHECK_EQ(textures.Dword(24), 1718u);
        CHECK_EQ(textures.Dword(28), 929u);
        for (UINT i = 0; i < cWin7; ++i)
        {
            CHECK_EQ(textures.Qword(32 + 24 * i), 0xC0000100ull + i);
            CHECK_EQ(textures.Qword(40 + 24 * i), 0x8A10ull + i);
            CHECK_EQ(textures.Qword(48 + 24 * i), 0x10001ull + i);
        }
        for (UINT off = 32 + 24 * cWin7; off < 232; off += 8)
            CHECK_EQ(textures.Qword(off), 0ull);
    }

    Msg stereo = Make(true, false, 0x40000062, 232);
    stereo.Dword(16) = 1;
    stereo.Qword(32) = 0xC0000100;
    stereo.Dword(56) = 2;                       // a stereo eye (the slicer's sender, docs/magnifier-plan.md §8.2)
    CHECK_EQ(Inbound(Table10240(), stereo.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    // A flag past the count is not looked at.
    Msg unused = Make(true, false, 0x40000062, 232);
    unused.Dword(16) = 1;
    unused.Dword(88) = 2;
    CHECK_EQ(Inbound(Table10240(), unused.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
}

// The capture (sync) becomes OpenDWM's form (docs/magnifier-plan.md §8.3): 10240's BOOL at +56 goes, Windows 7's +56
// QWORD comes from +64, and the slicer's BOOL from +72 follows at +64. udwm's reply (44 bytes) goes back as it is.
TEST(Translate10240_MagnifierCapture)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg capture = Make(true, true, 0x40000063, 76);
    capture.Dword(4) = 1;                       // flags
    for (UINT i = 0; i < 10; ++i)
        capture.Dword(8 + 4 * i) = 0x300 + i;   // MAGN_UPDATE_TEXTURES_PARAM
    capture.Qword(48) = 0x20316;
    capture.Qword(56) = 1;                      // the lens context's flag 0x40
    capture.Qword(64) = 0x1122334455667788ull;
    capture.Dword(72) = 1;                      // flag 0x80
    CHECK_EQ(Inbound(Table10240(), capture.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(capture.Dword(0), 0x4F000018u);
    CHECK_EQ(capture.Length(), 68);
    CHECK_EQ(capture.Dword(4), 1u);
    CHECK_EQ(capture.Dword(8), 0x300u);
    CHECK_EQ(capture.Dword(44), 0x309u);
    CHECK_EQ(capture.Qword(48), 0x20316ull);
    CHECK_EQ(capture.Qword(56), 0x1122334455667788ull);
    CHECK_EQ(capture.Dword(64), 1u);
    CHECK_EQ(capture.Qword(68), 0ull);
    CHECK_EQ(sync.idOriginal, 0x40000063u);
    CHECK_EQ(sync.idTranslated, 0x4F000018u);

    // udwm's reply (CMagnifierControl::OnMagnifierSyncApiMessage), written over the request: 44 bytes, the slices
    // taken at +40. Its id is Windows 7's reply id, which 10240's kernel does not read: unchanged.
    capture.Dword(0) = 0x4000004D;
    capture.Dword(4) = 0;
    capture.Dword(40) = 12;
    ((USHORT *)capture.rgb)[0] = 44;
    ((USHORT *)capture.rgb)[1] = 44 + 0x28;
    Outbound(capture.rgb, sync);
    CHECK_EQ(capture.Dword(0), 0x4000004Du);
    CHECK_EQ(capture.Length(), 44);
    CHECK_EQ(capture.Dword(40), 12u);
}

// Phase 4: the kernel's composition attributes. Windows 10 dropped Windows 7's 8 (FLIP3D_POLICY): 1-7 keep their
// numbers, 8-16 move up by one, 17 (cloak) and 19 (accent policy) become OpenDWM's own, 18 and 20 and up have no
// counterpart.
TEST(Translate10240_CompositionAttribute)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    static const UINT c_rg[][2] = {{2, 2}, {5, 5}, {7, 7}, {9, 10}, {11, 12}, {13, 14}, {16, 17}};
    for (const auto &pair : c_rg)
    {
        Msg set = Make(true, false, 0x4000002A, 28);
        set.Dword(16) = pair[0];        // attribute at +16
        set.Dword(20) = 4;
        CHECK_EQ(Inbound(Table10240(), set.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(set.Dword(0), 0x40000029u);
        CHECK_EQ(set.Dword(16), pair[1]);
    }
    Msg cloak = Make(true, false, 0x4000002A, 28);    // cloak: OpenDWM's own attribute (dwmredir hides the window)
    cloak.Dword(16) = 17;
    cloak.Dword(20) = 4;
    cloak.Dword(24) = 1;
    CHECK_EQ(Inbound(Table10240(), cloak.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(cloak.Dword(0), 0x40000029u);
    CHECK_EQ(cloak.Dword(16), 0x4Fu);
    CHECK_EQ(cloak.Dword(24), 1u);
    Msg cloaked = Make(true, false, 0x4000002A, 28);  // 18 (cloaked, a query): nothing for the stack
    cloaked.Dword(16) = 18;
    CHECK_EQ(Inbound(Table10240(), cloaked.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    Msg freeze = Make(true, false, 0x4000002A, 28);   // 20 (FreezeRepresentation), past the map's end: the same
    freeze.Dword(16) = 20;
    CHECK_EQ(Inbound(Table10240(), freeze.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    Msg get = Make(true, true, 0x4000002A, 40);
    get.Dword(4) = 1;
    get.Dword(16) = 18;                  // a get the stack cannot answer: answered, not dispatched
    CHECK_EQ(Inbound(Table10240(), get.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    Msg bounds = Make(true, true, 0x4000002A, 40);
    bounds.Dword(16) = 5;                // caption button bounds: dispatched, its reply gets 10240's id back
    CHECK_EQ(Inbound(Table10240(), bounds.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(sync.idOriginal, 0x4000002Au);
}

// The accent policy (docs/accent-plan.md): 10240's attribute 19, 16 bytes, becomes OpenDWM's attribute 0x50 in Windows
// 7's message, its bytes and length unchanged.
TEST(Translate10240_AccentPolicy)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    static const UINT c_rgPolicy[] = {2, 0x13, 0xD9000000, 0};     // the taskbar's: state, flags, colour, animation
    Msg set = Make(true, false, 0x4000002A, 40);
    set.Qword(8) = 0x100B8;              // hwnd
    set.Dword(16) = 19;
    set.Dword(20) = sizeof(c_rgPolicy);
    for (UINT i = 0; i < ARRAYSIZE(c_rgPolicy); i++)
        set.Dword(24 + 4 * i) = c_rgPolicy[i];
    CHECK_EQ(Inbound(Table10240(), set.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(set.Dword(0), 0x40000029u);
    CHECK_EQ(set.Qword(8), 0x100B8ull);
    CHECK_EQ(set.Dword(16), 0x50u);
    CHECK_EQ(set.Dword(20), 16u);
    for (UINT i = 0; i < ARRAYSIZE(c_rgPolicy); i++)
        CHECK_EQ(set.Dword(24 + 4 * i), c_rgPolicy[i]);
    CHECK_EQ(set.Length(), 40);
}

// Our own process's messages are Win7 already; connections and disconnections are not messages to translate.
TEST(Translate10240_PassThrough)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg self = Make(false, false, 0x40000022, 8, c_pidSelf);   // dwm.exe's StartupBegin to udwm
    CHECK_EQ(Inbound(Table10240(), self.rgb, c_pidSelf, reply, &sync, &state), ActionPass);
    CHECK_EQ(self.Dword(0), 0x40000022u);
    Msg connect = Make(false, false, 0, 0);
    ((USHORT *)connect.rgb)[2] = 10;            // LPC_CONNECTION_REQUEST
    CHECK_EQ(Inbound(Table10240(), connect.rgb, c_pidSelf, reply, &sync, &state), ActionPass);
    // dwmapi's ExtendFrame from another process: 0x1B -> 0x19, same layout.
    Msg extend = Make(false, true, 0x4000001B, 36);
    extend.Qword(12) = 0x2003A;
    CHECK_EQ(Inbound(Table10240(), extend.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(extend.Dword(0), 0x40000019u);
    CHECK_EQ(extend.Qword(12), 0x2003Au);
}

// Desktops (docs/win10-plan.md section 6): 10240 composes every desktop and names the one to show by its id. A window
// without a parent is its desktop's window; the switch then names that window, in OpenDWM's own message, which dwmredir
// answers after a flush. A desktop the kernel never announced, or has freed, is echoed.
TEST(Translate10240_Desktops)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    const UINT64 c_idDefault = 0x293B9EB000000004ull, c_idWinlogon = 0x2936949000000003ull;

    Msg toSwitch = Make(true, true, 0x4000000F, 16);
    toSwitch.Qword(8) = c_idWinlogon;
    CHECK_EQ(Inbound(Table10240(), toSwitch.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);   // not announced
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x4000000Fu);
    CHECK_EQ(state.idShown, 0ull);

    const struct { UINT64 hwnd, hwndParent, idDesktop; } c_rg[] = {
        {0x10010, 0, c_idDefault}, {0x1000A, 0, c_idWinlogon}, {0x20123, 0x10010, c_idDefault},
    };
    for (const auto &w : c_rg)
    {
        Msg m = Make(true, false, 0x40000011, 100);
        m.Qword(4) = w.hwnd;
        m.Qword(12) = w.hwndParent;
        m.Qword(88) = w.idDesktop;
        CHECK_EQ(Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), 0x4F000023u);
        CHECK_EQ(m.Length(), 56);
    }
    CHECK_EQ(DesktopWindow(state, c_idDefault), 0x10010ull);    // the top-level window did not replace it
    CHECK_EQ(DesktopWindow(state, c_idWinlogon), 0x1000Aull);
    CHECK_EQ(DesktopWindow(state, 0), 0ull);

    toSwitch = Make(true, true, 0x4000000F, 16);
    toSwitch.Dword(4) = 66;
    toSwitch.Qword(8) = c_idWinlogon;
    CHECK_EQ(Inbound(Table10240(), toSwitch.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(toSwitch.Dword(0), c_idDesktopSwitch);
    CHECK_EQ(toSwitch.Length(), 16);
    CHECK_EQ(toSwitch.Dword(4), 66u);
    CHECK_EQ(toSwitch.Qword(8), 0x1000Aull);
    CHECK_EQ(state.idShown, c_idWinlogon);
    CHECK_EQ(sync.idOriginal, 0x4000000Fu);     // the reply goes back with 10240's id
    CHECK_EQ(sync.idTranslated, c_idDesktopSwitch);

    Msg wrongSize = Make(true, true, 0x4000000F, 12);
    CHECK_EQ(Inbound(Table10240(), wrongSize.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);

    Msg free = Make(true, false, 0x40000010, 12);
    free.Qword(4) = c_idWinlogon;
    CHECK_EQ(Inbound(Table10240(), free.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    CHECK_EQ(DesktopWindow(state, c_idWinlogon), 0ull);
    CHECK_EQ(state.idShown, 0ull);
    toSwitch = Make(true, true, 0x4000000F, 16);
    toSwitch.Qword(8) = c_idWinlogon;
    CHECK_EQ(Inbound(Table10240(), toSwitch.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
}

// Shell windows: 10240 names every desktop's, the user's first when the DWM starts (the s1 tape). Windows 7's stack
// knows one, so it hears the shown desktop's: when that window changes, and (ShellWindowStale) when the shown desktop
// becomes known or changes. While no desktop is shown every message passes, as before. A ShellWindowStale message
// reaches the stack through the port, so it counts when it arrives (Injected), and not at all if the kernel's own
// messages have overtaken it.
TEST(Translate10240_ShellWindows)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    BYTE data[Translate::c_cbMaxMessage];
    USHORT cb = 0;
    const UINT64 c_idDefault = 0x293B9EB000000004ull, c_idWinlogon = 0x2936949000000003ull;
    auto shell = [&](UINT64 hwnd, UINT64 idDesktop, Msg *pOut) {
        Msg m = Make(true, false, 0x4000000D, 20);
        m.Qword(4) = hwnd;
        m.Qword(12) = idDesktop;
        Action action = Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state);
        *pOut = m;
        return action;
    };
    auto desktopWindow = [&](UINT64 hwnd, UINT64 idDesktop) {
        Msg m = Make(true, false, 0x40000011, 100);
        m.Qword(4) = hwnd;
        m.Qword(88) = idDesktop;
        Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state);
    };
    auto switchTo = [&](UINT64 idDesktop) {
        Msg m = Make(true, true, 0x4000000F, 16);
        m.Qword(8) = idDesktop;
        return Inbound(Table10240(), m.rgb, c_pidSelf, reply, &sync, &state);
    };
    // The ShellWindowStale message as the receive shim hands it back: a kernel datagram.
    auto arrives = [&]() {
        Msg m = Make(true, false, *(UINT *)data, cb);
        memcpy(m.Data(), data, cb);
        return Injected(Table10240(), m.rgb, &state);
    };
    Msg m;

    // The DWM's start: no desktop is shown yet, so both pass, and the stack ends with the last one's (none).
    desktopWindow(0x10010, c_idDefault);
    desktopWindow(0x1000A, c_idWinlogon);
    CHECK(!ShellWindowStale(Table10240(), &state, data, &cb));
    CHECK_EQ(shell(0x10128, c_idDefault, &m), ActionTranslated);
    CHECK_EQ(m.Dword(0), 0x4000000Eu);
    CHECK_EQ(m.Length(), 12);
    CHECK_EQ(m.Qword(4), 0x10128ull);
    CHECK_EQ(shell(0, c_idWinlogon, &m), ActionTranslated);
    CHECK_EQ(m.Qword(4), 0ull);
    CHECK(!ShellWindowStale(Table10240(), &state, data, &cb));

    // The user's desktop is the shown one (the receive shim's AnnounceShownDesktop): the stack is told its shell
    // window, once, and no second message is sent while the first is on its way.
    state.idShown = c_idDefault;
    CHECK(ShellWindowStale(Table10240(), &state, data, &cb));
    CHECK_EQ(cb, 12);
    CHECK_EQ(*(UINT *)data, 0x4000000Eu);
    CHECK_EQ(*(UINT64 *)(data + 4), 0x10128ull);
    CHECK(!ShellWindowStale(Table10240(), &state, data, &cb));
    CHECK_EQ(arrives(), ActionPass);
    CHECK(!ShellWindowStale(Table10240(), &state, data, &cb));

    // Another desktop's change is remembered and not passed on; the shown one's is.
    CHECK_EQ(shell(0x30000, c_idWinlogon, &m), ActionDrop);
    CHECK_EQ(shell(0x10130, c_idDefault, &m), ActionTranslated);
    CHECK_EQ(m.Qword(4), 0x10130ull);
    CHECK(!ShellWindowStale(Table10240(), &state, data, &cb));

    // A switch: the stack hears the other desktop's shell window, and the user's again on the way back.
    CHECK_EQ(switchTo(c_idWinlogon), ActionTranslated);
    CHECK(ShellWindowStale(Table10240(), &state, data, &cb));
    CHECK_EQ(*(UINT64 *)(data + 4), 0x30000ull);
    CHECK_EQ(arrives(), ActionPass);
    CHECK_EQ(switchTo(c_idDefault), ActionTranslated);
    CHECK(ShellWindowStale(Table10240(), &state, data, &cb));
    CHECK_EQ(*(UINT64 *)(data + 4), 0x10130ull);
    CHECK_EQ(arrives(), ActionPass);

    // The start as the VM has it: the shown desktop is known before the kernel has named its shell window. "None" is
    // sent, the kernel's message for that desktop overtakes it and is passed on, and the late "none" is not.
    State fresh = {};
    state = fresh;
    desktopWindow(0x10010, c_idDefault);
    state.idShown = c_idDefault;
    CHECK(ShellWindowStale(Table10240(), &state, data, &cb));
    CHECK_EQ(*(UINT64 *)(data + 4), 0ull);
    CHECK_EQ(shell(0x10128, c_idDefault, &m), ActionTranslated);
    CHECK_EQ(shell(0, c_idWinlogon, &m), ActionDrop);
    CHECK_EQ(arrives(), ActionDrop);
    CHECK(!ShellWindowStale(Table10240(), &state, data, &cb));

    // A desktop that never names a shell window has none: said once, to a stack that has heard nothing.
    state = fresh;
    desktopWindow(0x10010, c_idDefault);
    state.idShown = c_idDefault;
    CHECK(ShellWindowStale(Table10240(), &state, data, &cb));
    CHECK_EQ(arrives(), ActionPass);
    CHECK(!ShellWindowStale(Table10240(), &state, data, &cb));

    // Any other message of this process's own passes. No table (a build without one), or a message too short for the
    // desktop id: nothing.
    Msg other = Make(true, false, 0x40000007, 16);
    CHECK_EQ(Injected(Table10240(), other.rgb, &state), ActionPass);
    CHECK(!ShellWindowStale(nullptr, &state, data, &cb));
    Msg tooShort = Make(true, false, 0x4000000D, 12);
    CHECK_EQ(Inbound(Table10240(), tooShort.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
}

// Sign-in and sign-out (dwminit, in winlogon): both become the settings change dwm.exe sends itself on Windows 7, with
// this process as the sender (dwmredir refuses 0x4000002F from anyone else), so udwm reads the user's metrics, colours
// and shadows. The sign-out request is answered S_OK first.
TEST(Translate10240_UserSettings)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg logon = Make(false, false, 0x20000002, 32);
    logon.Qword(12) = 0x1F4;    // the user's keys: handles of another process, not used
    logon.Qword(20) = 0x1F8;
    CHECK_EQ(Inbound(Table10240(), logon.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(logon.Length(), 16);
    CHECK_EQ(logon.Total(), 16 + 40);
    CHECK_EQ(*(ULONG_PTR *)(logon.rgb + 8), (ULONG_PTR)c_pidSelf);
    CHECK_EQ(LpcType(logon.rgb), 3);
    CHECK_EQ(logon.Dword(0), 0x4000002Fu);
    CHECK_EQ(logon.Dword(4), 0u);
    CHECK_EQ(logon.Dword(8), 0x4000002Fu);
    CHECK_EQ(logon.Dword(12), 0x11Bu);
    CHECK_EQ(logon.Qword(16), 0ull);    // nothing of the handles is left behind

    Msg logoff = Make(false, true, 0x20000003, 8);
    logoff.Dword(4) = 0x80004005;
    CHECK_EQ(Inbound(Table10240(), logoff.rgb, c_pidSelf, reply, &sync, &state), ActionAnswerThenDispatch);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x20000003u);
    CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), 0);
    CHECK_EQ(*(UINT *)(reply + 0x18), 0x777u);
    CHECK_EQ(LpcType(logoff.rgb), 3);
    CHECK_EQ(logoff.Dword(0), 0x4000002Fu);
    CHECK_EQ(logoff.Dword(12), 0x11Bu);
    CHECK_EQ(*(ULONG_PTR *)(logoff.rgb + 8), (ULONG_PTR)c_pidSelf);

    // What the two say about the user's keys, asked before they are rewritten: the two handles of the sign-in
    // message, and "close them" at sign-out. Not from this process, and not without the table.
    ULONGLONG hkeyPreferences = 1, hkeyPolicies = 1;
    logon = Make(false, false, 0x20000002, 32);
    logon.Qword(12) = 0x1F4;
    logon.Qword(20) = 0x1F8;
    CHECK_EQ(UserKeysOf(Table10240(), logon.rgb, c_pidSelf, &hkeyPreferences, &hkeyPolicies), UserKeysHandedOver);
    CHECK_EQ(hkeyPreferences, 0x1F4ull);
    CHECK_EQ(hkeyPolicies, 0x1F8ull);
    CHECK_EQ(logon.Dword(0), 0x20000002u);
    logoff = Make(false, true, 0x20000003, 8);
    CHECK_EQ(UserKeysOf(Table10240(), logoff.rgb, c_pidSelf, &hkeyPreferences, &hkeyPolicies), UserKeysClosed);
    CHECK_EQ(hkeyPreferences, 0ull);
    Msg tooShort = Make(false, false, 0x20000002, 24);
    CHECK_EQ(UserKeysOf(Table10240(), tooShort.rgb, c_pidSelf, &hkeyPreferences, &hkeyPolicies), UserKeysUnchanged);
    Msg self = Make(false, false, 0x20000002, 32, c_pidSelf);
    CHECK_EQ(UserKeysOf(Table10240(), self.rgb, c_pidSelf, &hkeyPreferences, &hkeyPolicies), UserKeysUnchanged);
    Msg other = Make(false, true, 0x4000001B, 36);
    CHECK_EQ(UserKeysOf(Table10240(), other.rgb, c_pidSelf, &hkeyPreferences, &hkeyPolicies), UserKeysUnchanged);
    CHECK_EQ(UserKeysOf(nullptr, logon.rgb, c_pidSelf, &hkeyPreferences, &hkeyPolicies), UserKeysUnchanged);

    // winlogon's exit request at the session's end (dwminit DwmpRequestProcessShutdown): S_OK, then Windows 7's exit
    // request from uxsms, an 8-byte datagram, still from its sender (dwm.exe believes it from winlogon only).
    Msg end = Make(false, true, 0x20000001, 8);
    CHECK_EQ(Inbound(Table10240(), end.rgb, c_pidSelf, reply, &sync, &state), ActionAnswerThenDispatch);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x20000001u);
    CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), 0);
    CHECK_EQ(*(UINT *)(reply + 0x18), 0x777u);
    CHECK_EQ(LpcType(end.rgb), 3);
    CHECK_EQ(end.Dword(0), 0xF0000000u);
    CHECK_EQ(end.Length(), 8);
    CHECK_EQ(*(ULONG_PTR *)(end.rgb + 8), (ULONG_PTR)c_pidClient);

    UINT idWin7 = 0;
    CHECK_EQ(Classify(Table10240(), false, false, 0x20000002, &idWin7), ActionTranslated);
    CHECK_EQ(Classify(Table10240(), false, true, 0x20000003, &idWin7), ActionAnswerThenDispatch);
    CHECK_EQ(idWin7, 0x4000002Fu);
}

// ---- The receive shim (src/platform/Imports.cpp): ntdll NtReplyWaitReceivePort / NtReplyPort on the 10240 backend ----

namespace
{
Msg s_rgQueue[8];
void *s_rgContexts[8];      // the port context each queued message arrives with (null: the kernel's, a request)
int s_cQueue, s_iQueue, s_cReplies;
BYTE s_rgLastReply[Translate::c_cbMaxMessage];

REMOTE_PORT_VIEW s_rgViews[8];     // the ALPC view each queued message brings (ViewBase null: none)

NTSTATUS NTAPI FakeReceive(HANDLE, void **ppv, PORT_MESSAGE *, PORT_MESSAGE *pReceive)
{
    if (s_iQueue >= s_cQueue)
        return (NTSTATUS)0xC0000001;
    *ppv = s_rgContexts[s_iQueue];
    memcpy(pReceive, s_rgQueue[s_iQueue++].rgb, Translate::c_cbMaxMessage);
    return 0;
}

// The receive of later builds: the same queue through NtAlpcSendWaitReceivePort, its context and view in the message
// attributes the shim asks for (ALPC_MESSAGE_ATTRIBUTES; the view attribute at +0x08, ViewBase +0x18, ViewSize +0x20;
// the context attribute at +0x28).
NTSTATUS NTAPI FakeAlpcReceive(HANDLE, ULONG, PORT_MESSAGE *pSend, void *, PORT_MESSAGE *pReceive, SIZE_T *pcbReceive,
                               void *pvAttributes, LARGE_INTEGER *)
{
    BYTE *pAttributes = static_cast<BYTE *>(pvAttributes);
    if (pSend || !pcbReceive || *pcbReceive < Translate::c_cbMaxMessage || !pAttributes ||
        *(ULONG *)pAttributes != 0x60000000)
        return (NTSTATUS)0xC000000D;    // not a receive of a whole message with the view and the context
    if (s_iQueue >= s_cQueue)
        return (NTSTATUS)0xC0000001;
    ULONG uValid = 0x20000000;
    *(void **)(pAttributes + 0x28) = s_rgContexts[s_iQueue];
    if (s_rgViews[s_iQueue].ViewBase)
    {
        uValid |= 0x40000000;
        *(void **)(pAttributes + 0x18) = s_rgViews[s_iQueue].ViewBase;
        *(SIZE_T *)(pAttributes + 0x20) = s_rgViews[s_iQueue].ViewSize;
    }
    *(ULONG *)(pAttributes + 4) = uValid;
    memcpy(pReceive, s_rgQueue[s_iQueue++].rgb, Translate::c_cbMaxMessage);
    return 0;
}

NTSTATUS NTAPI FakeReply(HANDLE, PORT_MESSAGE *pReply)
{
    ++s_cReplies;
    memcpy(s_rgLastReply, pReply, c_cbHeader + pReply->DataLength);
    return 0;
}

struct ReceiveScope
{
    explicit ReceiveScope(DWORD build = Platform::c_build10240)
    {
        Platform::SetOsBuildForTests(build);
        *Platform::SlotForTests("NtReplyWaitReceivePort") = (void *)&FakeReceive;
        if (void **ppSlot = Platform::SlotForTests("NtAlpcSendWaitReceivePort"))    // none on Windows 7
            *ppSlot = (void *)&FakeAlpcReceive;
        *Platform::SlotForTests("NtReplyPort") = (void *)&FakeReply;
        s_cQueue = s_iQueue = s_cReplies = 0;
        memset(s_rgContexts, 0, sizeof(s_rgContexts));
        memset(s_rgViews, 0, sizeof(s_rgViews));
    }
    ~ReceiveScope() { FakeDwm::BindPlatformFakes(); }
};
}

// What CPortBase sees: a translated message, or a failed receive (it waits again) for one the translator consumed.
TEST(Translate10240_ReceiveShim)
{
    ReceiveScope scope;
    s_rgQueue[s_cQueue++] = Make(true, false, 0x40000011, 100);    // ChildCreate: translated
    s_rgQueue[s_cQueue++] = Make(true, false, 0x4000000E, 12);     // DesktopCreate: dropped
    s_rgQueue[s_cQueue++] = Make(true, true, 0x400000F0, 8);       // unknown sync: answered
    s_rgQueue[s_cQueue++] = Make(true, true, 0x40000019, 52);      // HitTest: translated, reply restored
    Msg m;
    void *pv = nullptr;
    PORT_MESSAGE *p = reinterpret_cast<PORT_MESSAGE *>(m.rgb);

    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
    CHECK_EQ(m.Dword(0), 0x4F000023u);
    CHECK_EQ(m.Length(), 56);

    CHECK(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p) < 0);
    CHECK_EQ(s_cReplies, 0);

    CHECK(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p) < 0);
    CHECK_EQ(s_cReplies, 1);
    CHECK_EQ(*(UINT *)(s_rgLastReply + c_cbHeader), 0x400000F0u);

    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
    CHECK_EQ(m.Dword(0), 0x40000017u);
    CHECK_EQ(NtReplyPort(nullptr, p), 0);   // udwm's answer goes back with 10240's id
    CHECK_EQ(s_cReplies, 2);
    CHECK_EQ(*(UINT *)(s_rgLastReply + c_cbHeader), 0x40000019u);
}

// DComp: the receive shim hands the handles a RegisterSharedVirtualDesktopVisual, a CreateDCompositionHwndTarget and a
// RegisterSharedThumbnailVisual brought into this process on with them, as OpenDWM's 0x4F000015, 0x4F000011 and
// 0x4F000013 (D5b, D2f, D5a: the stack closes them); one of another size is dropped, and no handle is read from it.
TEST(Translate10240_ReceiveShimClosesDCompHandles)
{
    ReceiveScope scope;
    HANDLE hDesktop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE hTarget = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE hThumbnail = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    s_rgQueue[s_cQueue] = Make(true, false, 0x40000051, 28);
    s_rgQueue[s_cQueue++].Qword(20) = reinterpret_cast<ULONG_PTR>(hDesktop);
    s_rgQueue[s_cQueue++] = Make(true, false, 0x40000051, 16);    // not 10240's size: no handle is read from it
    s_rgQueue[s_cQueue] = Make(true, false, 0x40000044, 24);
    s_rgQueue[s_cQueue++].Qword(0x10) = reinterpret_cast<ULONG_PTR>(hTarget);
    s_rgQueue[s_cQueue] = Make(true, false, 0x40000050, 89);
    memcpy(s_rgQueue[s_cQueue++].Data() + 81, &hThumbnail, sizeof(hThumbnail));
    Msg m;
    void *pv = nullptr;
    PORT_MESSAGE *p = reinterpret_cast<PORT_MESSAGE *>(m.rgb);
    DWORD dwFlags = 0;
    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
    CHECK_EQ(m.Dword(0), 0x4F000015u);
    CHECK_EQ(m.Qword(20), reinterpret_cast<ULONG_PTR>(hDesktop));
    CHECK(GetHandleInformation(hDesktop, &dwFlags) != FALSE);
    CHECK(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p) < 0);     // a dropped message ends a call
    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
    CHECK_EQ(m.Dword(0), 0x4F000011u);
    CHECK_EQ(m.Qword(0x10), reinterpret_cast<ULONG_PTR>(hTarget));
    CHECK(GetHandleInformation(hTarget, &dwFlags) != FALSE);
    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
    CHECK_EQ(m.Dword(0), 0x4F000013u);
    HANDLE hPassed = nullptr;
    memcpy(&hPassed, m.Data() + 81, sizeof(hPassed));
    CHECK(hPassed == hThumbnail);
    CHECK(GetHandleInformation(hThumbnail, &dwFlags) != FALSE);
    CloseHandle(hDesktop);
    CloseHandle(hTarget);
    CloseHandle(hThumbnail);
    CHECK_EQ(s_cReplies, 0);
}

// 19041: the shim closes the handle a dropped SetChildRootVisual (0x4000001D, 20 bytes, handle at +12) brought into
// this process and dispatches nothing; one of another size is dropped and its bytes are not read as a handle;
// CreateDCompositionHwndTarget (0x40000044, 24 bytes, P4) is translated to 0x4F000011 with its handle left open.
TEST(Translate19041_ReceiveShimClosesDroppedHandles)
{
    ReceiveScope scope(Platform::c_build19041);
    HANDLE hDropped = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE hKept = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE hTarget = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    s_rgQueue[s_cQueue] = Make(true, false, 0x4000001D, 20);
    s_rgQueue[s_cQueue].Qword(4) = 0x10170;
    s_rgQueue[s_cQueue++].Qword(12) = reinterpret_cast<ULONG_PTR>(hDropped);
    s_rgQueue[s_cQueue] = Make(true, false, 0x4000001D, 24);
    s_rgQueue[s_cQueue++].Qword(12) = reinterpret_cast<ULONG_PTR>(hKept);
    s_rgQueue[s_cQueue] = Make(true, false, 0x40000044, 24);
    s_rgQueue[s_cQueue].Qword(4) = 0x10170;
    s_rgQueue[s_cQueue++].Qword(16) = reinterpret_cast<ULONG_PTR>(hTarget);
    Msg m;
    void *pv = nullptr;
    PORT_MESSAGE *p = reinterpret_cast<PORT_MESSAGE *>(m.rgb);
    DWORD dwFlags = 0;
    CHECK(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p) < 0);
    CHECK(!GetHandleInformation(hDropped, &dwFlags));
    CHECK(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p) < 0);
    CHECK(GetHandleInformation(hKept, &dwFlags) != FALSE);
    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
    CHECK_EQ(m.Dword(0), 0x4F000011u);
    CHECK(GetHandleInformation(hTarget, &dwFlags) != FALSE);
    CHECK_EQ(s_cReplies, 0);
    CloseHandle(hKept);
    CloseHandle(hTarget);
}

// A serviced 19041 dwmapi sends a request's extra data as an ALPC view of the message (platform/MessageView.h): the
// shim hands that view to the request's dispatch in place of the connection's, and a message without one gets the
// connection's. Windows 7 receives as the original does, so its requests have the connection's view only.
TEST(Translate19041_ReceiveShimHandsOnTheMessagesView)
{
    BYTE rgbRegion[48] = {};
    PORT_CONTEXT context;
    memset(&context, 0, sizeof(context));
    context.view.Length = sizeof(REMOTE_PORT_VIEW);
    Msg m;
    void *pv = nullptr;
    PORT_MESSAGE *p = reinterpret_cast<PORT_MESSAGE *>(m.rgb);
    {
        ReceiveScope scope(Platform::c_build19041);
        s_rgQueue[s_cQueue] = Make(false, true, 0x40000021, 36);   // DwmEnableBlurBehindWindow, its region in the view
        s_rgContexts[s_cQueue] = &context;
        s_rgViews[s_cQueue].ViewBase = rgbRegion;
        s_rgViews[s_cQueue++].ViewSize = sizeof(rgbRegion);
        s_rgQueue[s_cQueue] = Make(false, true, 0x40000021, 36);   // and without a region
        s_rgContexts[s_cQueue++] = &context;

        CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
        CHECK(pv == &context);
        CHECK_EQ(m.Dword(0), 0x40000020u);
        const REMOTE_PORT_VIEW *pView = MessageView::Of(p, &context.view);
        CHECK(pView != &context.view);
        CHECK(pView->ViewBase == rgbRegion);
        CHECK(pView->ViewSize == sizeof(rgbRegion));
        CHECK(pView->Length == sizeof(REMOTE_PORT_VIEW));
        Msg other;
        CHECK(MessageView::Of(reinterpret_cast<PORT_MESSAGE *>(other.rgb), &context.view) == &context.view);

        CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
        CHECK(pv == &context);
        CHECK(MessageView::Of(p, &context.view) == &context.view);
    }
    {
        ReceiveScope scope(Platform::c_buildWin7Sp1);
        s_rgQueue[s_cQueue] = Make(false, true, 0x40000021, 36);
        s_rgContexts[s_cQueue] = &context;
        s_rgViews[s_cQueue].ViewBase = rgbRegion;
        s_rgViews[s_cQueue++].ViewSize = sizeof(rgbRegion);

        CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
        CHECK(pv == &context);
        CHECK_EQ(m.Dword(0), 0x40000021u);
        CHECK(MessageView::Of(p, &context.view) == &context.view);
    }
}

// PROTOCOL (docs/protocol.md): a connection of our dwmapi on protocol 1.x speaks Windows 7's language, so its messages
// skip the translator; the same bytes from a client without a hello (10240's dwmapi) are translated.
TEST(Translate10240_OpenDwmClientPassesThrough)
{
    ReceiveScope scope;
    PORT_CONTEXT ours = {}, native = {};
    ours.wProtocolMajor = 1;
    // Windows 7's DwmExtendFrameIntoClientArea id is 10240's DwmDefWindowProc, which 10240's table renames.
    s_rgContexts[s_cQueue] = &ours;
    s_rgQueue[s_cQueue++] = Make(false, true, 0x40000019, 36);
    s_rgContexts[s_cQueue] = &native;
    s_rgQueue[s_cQueue++] = Make(false, true, 0x40000019, 36);
    Msg m;
    void *pv = nullptr;
    PORT_MESSAGE *p = reinterpret_cast<PORT_MESSAGE *>(m.rgb);

    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
    CHECK(pv == &ours);
    CHECK_EQ(m.Dword(0), 0x40000019u);
    CHECK_EQ(m.Length(), 36);
    CHECK_EQ(NtReplyPort(nullptr, p), 0);   // the reply goes back as it is
    CHECK_EQ(*(UINT *)(s_rgLastReply + c_cbHeader), 0x40000019u);

    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, p), 0);
    CHECK_EQ(m.Dword(0), 0x40000017u);
}

// Phase 4: a client's connection request passes, and its process is what the admission check asks 10240 about
// (CheckDesktopByThreadId by the request's thread -> CheckProcessSession(the request's process)).
extern "C" BOOL WINAPI CheckDesktopByThreadId(DWORD dwThreadId);
namespace
{
DWORD s_dwSessionChecked;
BOOL WINAPI FakeCheckProcessSession(DWORD dwProcessId)
{
    s_dwSessionChecked = dwProcessId;
    return dwProcessId == 0x1234;
}
}

TEST(Translate10240_ConnectionRequestNamesTheClient)
{
    ReceiveScope scope;
    *Platform::SlotForTests("CheckProcessSession") = (void *)&FakeCheckProcessSession;
    Msg connect = Make(false, false, 0, 0, 0x1234);
    ((USHORT *)connect.rgb)[2] = LPC_CONNECTION_REQUEST;
    *(ULONG_PTR *)(connect.rgb + 0x10) = 0x5678;    // ClientId.UniqueThread
    s_rgQueue[s_cQueue++] = connect;
    Msg m;
    void *pv = nullptr;
    CHECK_EQ(NtReplyWaitReceivePort(nullptr, &pv, nullptr, reinterpret_cast<PORT_MESSAGE *>(m.rgb)), 0);
    CHECK_EQ(((USHORT *)m.rgb)[2], (USHORT)LPC_CONNECTION_REQUEST);
    s_dwSessionChecked = 0;
    CHECK(CheckDesktopByThreadId(0x5678));
    CHECK_EQ(s_dwSessionChecked, 0x1234u);
}
