// PORT10: the message translator (src/platform/Translate.h) with the table of builds 19041-19045
// (src/platform/Messages19041.inl, docs/win10-19041-plan.md P2). Synthetic messages in 19041's form; the recorded tapes
// are dwm_translate10's job (Translate10.cpp), and the receive shim's is in Translate10Tests.cpp.

#include <windows.h>
#include <string.h>

#include "Test.h"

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

Msg Make(bool fKernel, bool fSync, UINT id, USHORT cb)
{
    Msg m;
    memset(&m, 0, sizeof(m));
    ((USHORT *)m.rgb)[0] = cb;
    ((USHORT *)m.rgb)[1] = (USHORT)(cb + c_cbHeader);
    ((USHORT *)m.rgb)[2] = (USHORT)((fKernel ? 0x8000 : 0) | (fSync ? 1 : 3));
    *(ULONG_PTR *)(m.rgb + 8) = fKernel ? 0 : c_pidClient;
    *(UINT *)(m.rgb + 0x18) = 0x777;     // MessageId: a reply must keep it
    m.Dword(0) = id;
    return m;
}

// Every DWORD of the payload from +4 a value of its own offset, so that a test sees where each one went.
void Fill(Msg *pm, USHORT cb)
{
    for (UINT off = 4; off + 4 <= cb; off += 4)
        pm->Dword(off) = 0x1000 + off;
}

const Table *Table19041() { return TableForBuild(Platform::c_build19041); }
}

// 19041-19045 share one table (servicing and the enablement packages send the same stream: the plan's §7 Revisions),
// which is not 10240's; the builds around them have none.
TEST(Translate19041_TableForBuild)
{
    CHECK(Table19041() != nullptr);
    for (DWORD build = Platform::c_build19041; build <= Platform::c_build19045; ++build)
        CHECK(TableForBuild(build) == Table19041());
    CHECK(TableForBuild(Platform::c_build10240) != Table19041());
    CHECK(TableForBuild(19040) == nullptr);
    CHECK(TableForBuild(19046) == nullptr);
    CHECK(TableForBuild(22000) == nullptr);
}

// CreateSprite (180 bytes): the 136-byte window info at +40 keeps Windows 7's first 40 bytes; its new flags word at +80
// goes and the foreground bit at +84 takes Windows 7's +80, in Windows 7's 84 bytes.
TEST(Translate19041_CreateSprite)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg m = Make(true, false, 0x40000002, 180);
    Fill(&m, 180);
    m.Dword(80) = 0x38100018;       // the window's flags (19041's tagWND +0x28 -> +0xE8)
    m.Dword(84) = 1;                // foreground
    CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Dword(0), 0x40000002u);
    CHECK_EQ(m.Length(), 84);
    CHECK_EQ(m.Total(), 84 + 0x28);
    for (UINT off = 4; off < 80; off += 4)
    {
        if (off != 36)
            CHECK_EQ(m.Dword(off), 0x1000 + off);  // sprite, window, rectangle, the info's RECTs and styles
    }
    CHECK_EQ(m.Dword(36), 0x44u);           // the flags, renumbered (Translate19041_SpriteFlags): 0x1024 -> 0x44
    CHECK_EQ(m.Dword(80), 1u);
    for (UINT off = 84; off < 180; off += 4)
        CHECK_EQ(m.Dword(off), 0u);             // nothing of 19041's form left behind
    CHECK_EQ(sync.idOriginal, 0u);
}

// UpdateSprite (196 bytes): the window info at +20 is 136 bytes, so what follows it moves to Windows 7's offsets: the
// cached attributes to +60, HLSURF to +72, the redirection style and surface size to +80..+91.
TEST(Translate19041_UpdateSprite)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg m = Make(true, false, 0x40000006, 196);
    Fill(&m, 196);
    m.Qword(4) = 0x55667788ull;     // HSPRITE
    m.Qword(188) = 0x123456789ull;  // 19041's resize DComp SynchronizationObject handle
    ULONGLONG hsprite = 0;
    CHECK_EQ(ResizeSyncOf(Table19041(), m.rgb, &hsprite), 0x123456789ull);
    CHECK_EQ(hsprite, 0x55667788ull);
    CHECK_EQ(ResizeSyncOf(TableForBuild(Platform::c_build10240), m.rgb, &hsprite), 0ull);
    CHECK_EQ(hsprite, 0ull);
    m.Dword(4) = 0x1004;
    m.Dword(8) = 0x1008;
    CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Dword(0), 0x40000006u);
    CHECK_EQ(m.Length(), 92);
    for (UINT off = 4; off < 60; off += 4)
    {
        if (off != 12)
            CHECK_EQ(m.Dword(off), 0x1000 + off);  // sprite, has-info, the two RECTs, the styles
    }
    CHECK_EQ(m.Dword(12), 0x14u);           // the flags, renumbered
    for (UINT off = 60; off < 92; off += 4)
        CHECK_EQ(m.Dword(off), 0x1000 + off + 96);
    for (UINT off = 92; off < 196; off += 4)
        CHECK_EQ(m.Dword(off), 0u);

    // No resize sync handle on a plain UpdateSprite (0 at +188) or CreateSprite.
    Msg plain = Make(true, false, 0x40000006, 196);
    plain.Qword(4) = 0x55667788ull;
    CHECK_EQ(ResizeSyncOf(Table19041(), plain.rgb, &hsprite), 0ull);
    CHECK_EQ(hsprite, 0ull);
    Msg create = Make(true, false, 0x40000002, 180);
    CHECK_EQ(ResizeSyncOf(Table19041(), create.rgb, &hsprite), 0ull);
}

// The sprite flags of CreateSprite (+36) and UpdateSprite (+12): 19041 has no bit for Windows 7's 0x08, so 0x08-0x40 become
// 0x10-0x80; 0x01-0x04 stay; 0x100 (a held-back UpdateSprite) and 0x200 (a synchronized resize) become OpenDWM's own
// (dwmredir's OpenDwmSpriteFlags); 0x80 and what is above are cleared. A new surface (19041's 0x08) is Windows 7's 0x10, which dwmredir takes the HLSURF on.
TEST(Translate19041_SpriteFlags)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    static const UINT c_rg[][2] = {
        {0x01, 0x01}, {0x02, 0x02}, {0x04, 0x04}, {0x08, 0x10}, {0x10, 0x20}, {0x20, 0x40}, {0x40, 0x80},
        {0x80, 0}, {0x100, 0x40000000}, {0x200, 0x80000000}, {0x400, 0}, {0x8000000, 0},
        {0x0B, 0x13}, {0x1F, 0x37}, {0x10B, 0x40000013}, {0x3FF, 0xC00000F7},
    };
    for (const auto &pair : c_rg)
    {
        Msg update = Make(true, false, 0x40000006, 196);
        update.Dword(12) = pair[0];
        CHECK_EQ(Inbound(Table19041(), update.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(update.Dword(12), pair[1]);
        Msg create = Make(true, false, 0x40000002, 180);
        create.Qword(12) = 0x10170;         // the window: untouched
        create.Dword(36) = pair[0];
        CHECK_EQ(Inbound(Table19041(), create.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(create.Dword(36), pair[1]);
        CHECK_EQ(create.Qword(12), 0x10170ull);
    }
}

// ChildCreate (112 bytes): 10240's 100 and the creating process (+100, +104). OpenDWM's ChildCreate as on 10240: the first
// 48 bytes, fDpiAware 1, the flags at +52; a window without a parent is its desktop's window.
TEST(Translate19041_ChildCreate)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    const UINT64 c_idDesktop = 0xAC7532C800000004ull;     // the s1 tape's user desktop
    Msg m = Make(true, false, 0x40000011, 112);
    Fill(&m, 112);
    m.Qword(4) = 0x10010;
    m.Qword(12) = 0;
    m.Qword(88) = c_idDesktop;
    m.Dword(96) = 0x00100018;
    m.Dword(100) = 0x12C0;          // the process
    m.Qword(104) = 0x573;           // its sequence number
    CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Dword(0), 0x4F000023u);
    CHECK_EQ(m.Length(), 56);
    CHECK_EQ(m.Qword(4), 0x10010ull);
    for (UINT off = 20; off < 48; off += 4)
        CHECK_EQ(m.Dword(off), 0x1000 + off);
    CHECK_EQ(m.Dword(48), 1u);
    CHECK_EQ(m.Dword(52), 0x00100018u);
    for (UINT off = 56; off < 112; off += 4)
        CHECK_EQ(m.Dword(off), 0u);
    CHECK_EQ(DesktopWindow(state, c_idDesktop), 0x10010ull);

    Msg old = Make(true, false, 0x40000011, 100);   // 10240's size from a 19041 kernel: unknown, dropped
    CHECK_EQ(Inbound(Table19041(), old.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
}

// The child family moved down by one on 10240 and stays there; 19041 moved the messages after ChildStyleChange again
// (ChildClipRgnChange is gone). Each keeps its payload under its Windows 7 id; ChildLink loses its ZBID.
TEST(Translate19041_Renumbered)
{
    struct Case { UINT id; USHORT cb; UINT idWin7; USHORT cbWin7; } c_rg[] = {
        { 0x40000003, 12, 0x40000003, 12 },     // DestroySprite
        { 0x40000004, 24, 0x40000004, 24 },     // DirtySprite
        { 0x40000005, 20, 0x40000005, 20 },     // ZorderSprite
        { 0x40000007, 16, 0x40000007, 16 },     // ShowSprite
        { 0x4000000C, 16, 0x4000000C, 16 },     // ActivationChange
        { 0x40000012, 32, 0x40000011, 28 },     // ChildLink
        { 0x40000013, 20, 0x40000012, 20 },     // ChildUnlink
        { 0x40000014, 12, 0x40000013, 12 },     // ChildDestroy
        { 0x40000015, 64, 0x40000014, 64 },     // ChildMoveSize
        { 0x40000016, 20, 0x40000015, 20 },     // ChildStyleChange
        { 0x4000001B, 12, 0x4000001A, 12 },     // TopLevelMouseLeave
        { 0x4000002B, 96, 0x4F00001E, 96 },     // SetTransition
        { 0x40000032, 20, 0x40000034, 20 },     // GhostChange
        { 0x40000034, 40, 0x40000036, 40 },     // SignalGhost
        { 0x40000035, 20, 0x40000037, 20 },     // OwnerChange
        { 0x40000036,  4, 0x4000003A,  4 },     // DisplayModeChange
        { 0x4000003A, 20, 0x4F000019, 20 },     // DxBindSwapChain
        { 0x40000044, 24, 0x4F000011, 24 },     // CreateDCompositionHwndTarget
        { 0x40000045, 16, 0x4F000012, 16 },     // DestroyDCompositionHwndTarget
        { 0x4000004F, 89, 0x4F000013, 89 },     // RegisterSharedThumbnailVisual
        { 0x40000050, 28, 0x4F000015, 28 },     // RegisterSharedVirtualDesktopVisual
        { 0x40000057,  4, 0x4F000024,  4 },     // EditionUpdateCursorAsync
        { 0x40000068, 40, 0x40000050, 40 },     // SendWindowArrangingData
        { 0x80000008, 12, 0x8000000A, 12 },     // SnapshotWindow
    };
    for (const Case &c : c_rg)
    {
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        Msg m = Make(true, false, c.id, c.cb);
        Fill(&m, c.cb);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), c.idWin7);
        CHECK_EQ(m.Length(), c.cbWin7);
        for (UINT off = 4; off + 4 <= c.cbWin7; off += 4)
            CHECK_EQ(m.Dword(off), 0x1000 + off);
        for (UINT off = c.cbWin7; off + 4 <= c.cb; off += 4)
            CHECK_EQ(m.Dword(off), 0u);
    }
}

// The kernel's requests: renamed ones get their reply's id back; NotifyMinimizing is answered at once and dispatched as
// Windows 7's datagram; the flush becomes Windows 7's AsyncFlush; the queue flush is echoed.
TEST(Translate19041_SyncRequests)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    struct Case { UINT id; USHORT cb; UINT idWin7; USHORT cbWin7; } c_rg[] = {
        { 0x40000018, 52, 0x40000017, 52 },     // HitTestQuery
        { 0x40000019, 156, 0x40000018, 156 },   // GetTitleBarInfo
        { 0x40000034, 40, 0x40000036, 40 },     // SignalGhost
        { 0x80000009, 8, 0x80000011, 4 },       // FlushForceRenderAndWaitForBatch
    };
    for (const Case &c : c_rg)
    {
        Msg m = Make(true, true, c.id, c.cb);
        Fill(&m, c.cb);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), c.idWin7);
        CHECK_EQ(m.Length(), c.cbWin7);
        CHECK_EQ(sync.idOriginal, c.id);
        CHECK_EQ(sync.idTranslated, c.idWin7);
        Outbound(m.rgb, sync);
        CHECK_EQ(m.Dword(0), c.id);
    }

    Msg minimizing = Make(true, true, 0x40000001, 12);
    minimizing.Qword(4) = 0x3004C;
    CHECK_EQ(Inbound(Table19041(), minimizing.rgb, c_pidSelf, reply, &sync, &state), ActionAnswerThenDispatch);
    CHECK_EQ(DataLength(reply), 12);
    CHECK_EQ(*(UINT *)(reply + 0x18), 0x777u);
    CHECK_EQ(LpcType(minimizing.rgb), 0x8003);
    CHECK_EQ(minimizing.Qword(4), 0x3004Cull);

    Msg queue = Make(true, true, 0x4000001C, 4);
    CHECK_EQ(Inbound(Table19041(), queue.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(DataLength(reply), 4);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x4000001Cu);

    // 10240's ids of these requests are other messages here, or none: an unknown request is echoed, never dispatched.
    Msg old = Make(true, true, 0x4000001D, 4);
    CHECK_EQ(Inbound(Table19041(), old.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x4000001Du);
}

// The magnifier (docs/magnifier-plan.md §9): 10240's messages one id up, in 10240's layouts. Each becomes what 10240's
// becomes: Windows 7's message without the desktop id, or OpenDWM's slicer.
TEST(Translate19041_Magnifier)
{
    struct Case { UINT id; USHORT cb; UINT idWin7; USHORT cbWin7; } c_rg[] = {
        { 0x4000005F,  24, 0x40000047,  16 },   // MagnCreate
        { 0x40000060,  20, 0x40000048,  12 },   // MagnDestroy
        { 0x40000061, 120, 0x40000049, 112 },   // MagnSetWindowColorTransform
        { 0x40000062, 232, 0x4000004A, 232 },   // MagnSetWindowFilterList
        { 0x40000066, 112, 0x4000004E, 104 },   // MagnSetDesktopColorTransform
        { 0x40000067,  28, 0x4000004F,  20 },   // MagnSetDesktopTransform
        { 0x40000069,  44, 0x4F000017,  36 },   // MagnSetWindowSlicer
    };
    const Table *pTable10240 = TableForBuild(Platform::c_build10240);
    for (const Case &c : c_rg)
    {
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        Msg m = Make(true, false, c.id, c.cb);
        Fill(&m, c.cb);
        Msg m10240 = Make(true, false, c.id - 1, c.cb);
        Fill(&m10240, c.cb);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(Inbound(pTable10240, m10240.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), c.idWin7);
        CHECK_EQ(m.Length(), c.cbWin7);
        CHECK_EQ(m.Total(), c.cbWin7 + c_cbHeader);
        CHECK(memcmp(m.rgb, m10240.rgb, sizeof(m.rgb)) == 0);
        Msg odd = Make(true, false, c.id, c.cb - 4);            // another size: not 19041's message
        CHECK_EQ(Inbound(Table19041(), odd.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    }

    // The desktop id goes: MagnCreate's flag moves from +20 to Windows 7's +12.
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg create = Make(true, false, 0x4000005F, 24);
    create.Qword(4) = 0x20316;
    create.Qword(12) = 0x293B9EB000000004ull;
    create.Dword(20) = 1;
    CHECK_EQ(Inbound(Table19041(), create.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(create.Dword(0), 0x40000047u);
    CHECK_EQ(create.Qword(4), 0x20316ull);
    CHECK_EQ(create.Dword(12), 1u);
    CHECK_EQ(create.Qword(16), 0ull);

    // The shared textures (and the slicer's destinations): Windows 7's entries of 24 bytes; a stereo eye drops the list.
    Msg textures = Make(true, false, 0x40000063, 232);
    textures.Qword(8) = 0x20316;
    textures.Dword(16) = 2;
    textures.Dword(20) = 87;
    for (UINT i = 0; i < 2; ++i)
    {
        textures.Qword(32 + 32 * i) = 0xC0000100 + i;
        textures.Qword(40 + 32 * i) = 0x8A10 + i;
        textures.Qword(48 + 32 * i) = 0x10001 + i;
    }
    textures.Qword(224) = 0x293B9EB000000004ull;
    CHECK_EQ(Inbound(Table19041(), textures.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(textures.Dword(0), 0x4000004Bu);
    CHECK_EQ(textures.Length(), 224);
    CHECK_EQ(textures.Dword(16), 2u);
    CHECK_EQ(textures.Qword(32), 0xC0000100ull);
    CHECK_EQ(textures.Qword(56), 0xC0000101ull);
    CHECK_EQ(textures.Qword(64), 0x8A11ull);
    CHECK_EQ(textures.Qword(72), 0x10002ull);
    CHECK_EQ(textures.Qword(80), 0ull);
    // The colour filter (SetDesktopColorTransform), which 10240 has not: OpenDWM's own message, the desktop id cut.
    Msg filter = Make(true, false, 0x4000006C, 112);
    Fill(&filter, 112);
    CHECK_EQ(Inbound(Table19041(), filter.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(filter.Dword(0), 0x4F000025u);
    CHECK_EQ(filter.Length(), 104);
    for (UINT off = 4; off < 104; off += 4)
        CHECK_EQ(filter.Dword(off), 0x1000 + off + 8);
    Msg stereo = Make(true, false, 0x40000063, 232);
    stereo.Dword(16) = 1;
    stereo.Dword(56) = 2;
    CHECK_EQ(Inbound(Table19041(), stereo.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
}

// The magnifier's capture (sync, 76 bytes): OpenDWM's capture, as on 10240 (10240's BOOL at +56 goes, the QWORD and the
// slicer's BOOL follow). udwm's 44-byte reply goes back with its own id, which the sender does not read.
TEST(Translate19041_MagnifierCapture)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg capture = Make(true, true, 0x40000064, 76);
    capture.Dword(4) = 1;
    for (UINT i = 0; i < 10; ++i)
        capture.Dword(8 + 4 * i) = 0x300 + i;
    capture.Qword(48) = 0x20316;
    capture.Qword(56) = 1;
    capture.Qword(64) = 0x1122334455667788ull;
    capture.Dword(72) = 1;
    CHECK_EQ(Inbound(Table19041(), capture.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(capture.Dword(0), 0x4F000018u);
    CHECK_EQ(capture.Length(), 68);
    CHECK_EQ(capture.Dword(4), 1u);
    CHECK_EQ(capture.Dword(8), 0x300u);
    CHECK_EQ(capture.Dword(44), 0x309u);
    CHECK_EQ(capture.Qword(48), 0x20316ull);
    CHECK_EQ(capture.Qword(56), 0x1122334455667788ull);
    CHECK_EQ(capture.Dword(64), 1u);
    CHECK_EQ(capture.Qword(68), 0ull);
    CHECK_EQ(sync.idOriginal, 0x40000064u);
    CHECK_EQ(sync.idTranslated, 0x4F000018u);

    capture.Dword(0) = 0x4000004D;
    capture.Dword(4) = 0;
    capture.Dword(40) = 0;
    ((USHORT *)capture.rgb)[0] = 44;
    ((USHORT *)capture.rgb)[1] = 44 + c_cbHeader;
    Outbound(capture.rgb, sync);
    CHECK_EQ(capture.Length(), 44);
    CHECK_EQ(capture.Dword(4), 0u);
    CHECK_EQ(*(UINT *)(capture.rgb + 0x18), 0x777u);
}

// CaptureSurfaceBits (48 bytes, 10240's without its flags): a read of the screen is Windows 7's 32-byte request; a
// window's capture is answered with a failed 0x80000007 reply.
TEST(Translate19041_CaptureBits)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg m = Make(true, true, 0x80000006, 48);
    m.Qword(4) = 0x3FF0000000000000ull;
    m.Dword(12) = 10;
    m.Dword(16) = 20;
    m.Dword(20) = 300;
    m.Dword(24) = 200;
    m.Dword(28) = 87;
    m.Qword(32) = 0x123456789ABull;
    CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Length(), 32);
    CHECK_EQ(m.Dword(0), 0x80000006u);
    CHECK_EQ(m.Dword(4), 10u);
    CHECK_EQ(m.Dword(16), 200u);
    CHECK_EQ(m.Dword(20), 87u);
    CHECK_EQ(m.Qword(24), 0x123456789ABull);
    CHECK_EQ(m.Qword(32), 0ull);
    CHECK_EQ(m.Qword(40), 0ull);

    Msg w = Make(true, true, 0x80000006, 48);
    w.Qword(40) = 0x10170;
    CHECK_EQ(Inbound(Table19041(), w.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(DataLength(reply), 20);
    CHECK_EQ(*(UINT *)(reply + c_cbHeader), 0x80000007u);
    CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), (LONG)0x80004001);

    Msg old = Make(true, true, 0x80000006, 52);     // 10240's size: unknown, echoed
    CHECK_EQ(Inbound(Table19041(), old.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    CHECK_EQ(DataLength(reply), 52);
}

// Messages for features 19041 does not have here yet carry handles the kernel opened in this process: each is dropped
// and names its handle for the caller to close (DirectComposition: P4). An empty one names none.
TEST(Translate19041_HandlesOfDroppedMessages)
{
    struct Case { UINT id; USHORT cb; UINT off; } c_rg[] = {
        { 0x4000001D, 20, 12 },     // SetChildRootVisual
    };
    for (const Case &c : c_rg)
    {
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        Msg m = Make(true, false, c.id, c.cb);
        m.Qword(4) = 0x10170;
        const ULONGLONG hHandle = 0x3A4;
        memcpy(m.Data() + c.off, &hHandle, sizeof(hHandle));
        CHECK_EQ(HandleToClose(Table19041(), m.rgb), 0x3A4ull);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
        Msg none = Make(true, false, c.id, c.cb);
        CHECK_EQ(HandleToClose(Table19041(), none.rgb), 0ull);
        Msg other = Make(true, false, c.id, c.cb + 4);  // another size: not this message, no handle read
        memcpy(other.Data() + c.off, &hHandle, sizeof(hHandle));
        CHECK_EQ(HandleToClose(Table19041(), other.rgb), 0ull);
    }
    Msg destroy = Make(true, false, 0x40000045, 16);
    CHECK_EQ(HandleToClose(Table19041(), destroy.rgb), 0ull);
}

// UpdateVisRgn (0x81) and UpdateLargeVisRgn (0x82): type 2 (window hrgnClip) becomes Windows 7's ChildClipRgnChange
// (0x40000016, 12 bytes) once the final chunk arrives, types 0 and 1 (the topmost and bottom DComp target's) OpenDWM's
// 0x4F000027 (id, hwnd, fTopmost, the count and the rectangles, or ~0 when the message has not all); intermediate chunks and other types are dropped. UpdateLargeVisRgn's region (+12) is always returned by RegionToDelete so Imports.cpp deletes it whether
// dropped or translated; another size names none; HandleToClose never names it.
TEST(Translate19041_VisibleRegions)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};

    // UpdateVisRgn: types 0 and 1 are a target's region. Type 3 is dropped.
    for (UINT uType = 0; uType < 2; ++uType)
    {
        Msg m = Make(true, false, 0x40000081, 60);
        Fill(&m, 60);
        m.Qword(4) = 0x10170;
        m.Dword(12) = 0;
        m.Dword(16) = 2;
        m.Dword(20) = uType;
        m.Dword(24) = 2;
        CHECK_EQ(RegionToDelete(Table19041(), m.rgb), 0ull);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), 0x4F000027u);
        CHECK_EQ(m.Length(), 52);
        CHECK_EQ(m.Qword(4), 0x10170ull);
        CHECK_EQ(m.Dword(12), uType == 0 ? 1u : 0u);
        CHECK_EQ(m.Dword(16), 2u);
        for (UINT off = 20; off < 52; off += 4)
            CHECK_EQ(m.Dword(off), 0x1000 + off + 8);
        CHECK_EQ(m.Dword(52), 0u);
        CHECK_EQ(m.Dword(56), 0u);
    }
    // A count the message has no room for is not believed.
    {
        Msg m = Make(true, false, 0x40000081, 44);
        m.Dword(16) = 5;
        m.Dword(24) = 5;
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Length(), 20);
        CHECK_EQ(m.Dword(16), ~0u);
    }
    {
        Msg m = Make(true, false, 0x40000081, 44);
        m.Dword(16) = 1;
        m.Dword(20) = 3;
        m.Dword(24) = 1;
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    }
    // A region in two chunks is one report, without rectangles.
    {
        Msg chunk1 = Make(true, false, 0x40000081, 28 + 27 * 16);
        chunk1.Dword(16) = 28;
        chunk1.Dword(20) = 1;
        chunk1.Dword(24) = 27;
        CHECK_EQ(Inbound(Table19041(), chunk1.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
        Msg chunk2 = Make(true, false, 0x40000081, 28 + 16);
        chunk2.Dword(12) = 27;
        chunk2.Dword(16) = 28;
        chunk2.Dword(20) = 1;
        chunk2.Dword(24) = 1;
        CHECK_EQ(Inbound(Table19041(), chunk2.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(chunk2.Dword(0), 0x4F000027u);
        CHECK_EQ(chunk2.Length(), 20);
        CHECK_EQ(chunk2.Dword(16), ~0u);
    }

    // UpdateVisRgn: type 2 single chunk (and empty/cleared 28-byte region) translates to ChildClipRgnChange.
    {
        Msg m = Make(true, false, 0x40000081, 92);
        Fill(&m, 92);
        m.Qword(4) = 0x10170;
        m.Dword(12) = 0;
        m.Dword(16) = 4;
        m.Dword(20) = 2;
        m.Dword(24) = 4;
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), 0x40000016u);
        CHECK_EQ(m.Length(), 12);
        CHECK_EQ(m.Qword(4), 0x10170ull);
        for (UINT off = 12; off < 92; off += 4)
            CHECK_EQ(m.Dword(off), 0u);
    }
    {
        Msg cleared = Make(true, false, 0x40000081, 28);
        cleared.Qword(4) = 0x20280;
        cleared.Dword(12) = 0;
        cleared.Dword(16) = 0;
        cleared.Dword(20) = 2;
        cleared.Dword(24) = 0;
        CHECK_EQ(Inbound(Table19041(), cleared.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(cleared.Dword(0), 0x40000016u);
        CHECK_EQ(cleared.Length(), 12);
        CHECK_EQ(cleared.Qword(4), 0x20280ull);
    }

    // UpdateVisRgn: multi-chunk type 2 drops the first chunk and translates only the final chunk.
    {
        Msg chunk1 = Make(true, false, 0x40000081, 28 + 27 * 16);
        chunk1.Qword(4) = 0x30390;
        chunk1.Dword(12) = 0;
        chunk1.Dword(16) = 30;
        chunk1.Dword(20) = 2;
        chunk1.Dword(24) = 27;
        CHECK_EQ(Inbound(Table19041(), chunk1.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);

        Msg chunk2 = Make(true, false, 0x40000081, 28 + 3 * 16);
        chunk2.Qword(4) = 0x30390;
        chunk2.Dword(12) = 27;
        chunk2.Dword(16) = 30;
        chunk2.Dword(20) = 2;
        chunk2.Dword(24) = 3;
        CHECK_EQ(Inbound(Table19041(), chunk2.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(chunk2.Dword(0), 0x40000016u);
        CHECK_EQ(chunk2.Length(), 12);
        CHECK_EQ(chunk2.Qword(4), 0x30390ull);
    }

    // UpdateVisRgn: truncated message (< 28 bytes) is dropped.
    {
        Msg shortMsg = Make(true, false, 0x40000081, 24);
        shortMsg.Dword(20) = 2;
        CHECK_EQ(Inbound(Table19041(), shortMsg.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    }

    // UpdateLargeVisRgn: the same without chunks; RegionToDelete always names the HRGN at +12, which does not go on.
    {
        Msg m = Make(true, false, 0x40000082, 24);
        m.Qword(4) = 0x10170;
        m.Qword(12) = 0x5A04ABCDull;
        m.Dword(20) = 1;
        CHECK_EQ(RegionToDelete(Table19041(), m.rgb), 0x5A04ABCDull);
        CHECK_EQ(HandleToClose(Table19041(), m.rgb), 0ull);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), 0x4F000027u);
        CHECK_EQ(m.Length(), 20);
        CHECK_EQ(m.Dword(12), 0u);
        CHECK_EQ(m.Dword(16), ~0u);
        CHECK_EQ(m.Dword(20), 0u);
    }
    {
        Msg m = Make(true, false, 0x40000082, 24);
        m.Qword(4) = 0x10170;
        m.Qword(12) = 0x5A04ABCDull;
        m.Dword(20) = 2;
        CHECK_EQ(RegionToDelete(Table19041(), m.rgb), 0x5A04ABCDull);
        CHECK_EQ(HandleToClose(Table19041(), m.rgb), 0ull);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), 0x40000016u);
        CHECK_EQ(m.Length(), 12);
        CHECK_EQ(m.Qword(4), 0x10170ull);
        CHECK_EQ(m.Qword(12), 0ull);
        CHECK_EQ(m.Dword(20), 0u);
    }
    Msg other = Make(true, false, 0x40000082, 28);
    other.Qword(12) = 0x5A04ABCDull;
    CHECK_EQ(RegionToDelete(Table19041(), other.rgb), 0ull);
    Msg handle = Make(true, false, 0x40000044, 24);
    handle.Qword(16) = 0x3A4;
    CHECK_EQ(RegionToDelete(Table19041(), handle.rgb), 0ull);
    Msg mNull = Make(true, false, 0x40000082, 24);
    mNull.Qword(12) = 0x5A04ABCDull;
    CHECK_EQ(RegionToDelete(nullptr, mNull.rgb), 0ull);
}

// Windows' own 19041 dwmapi (docs/win10-19041-plan.md §7 Q4): 10240's requests under 19041's ids and sizes, renamed or
// resized to Windows 7's or OpenDWM's, and a sync reply gets 19041's id back. The colorization keeps Windows 7's seven
// fields; 19041's eighth is cut.
TEST(Translate19041_UserRequests)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    struct Case { UINT id; bool fSync; USHORT cb; UINT idWin7; USHORT cbWin7; } c_rg[] = {
        { 0x4000001A, true, 36, 0x40000019, 36 },     // DwmExtendFrameIntoClientArea
        { 0x40000021, true, 36, 0x40000020, 36 },     // DwmEnableBlurBehindWindow
        { 0x40000018, true, 60, 0x40000017, 60 },     // DwmDefWindowProc
        { 0x4000001B, false, 20, 0x4000001A, 20 },    // DwmDefWindowProc's notification
        { 0x40000028, true, 44, 0x40000027, 44 },     // DwmpSetColorizationParameters
        { 0x40000072, true, 36, 0x4F00001B, 36 },     // DwmpUpdateAccentBlurRect
        { 0x40000054, true, 24, 0x4F000021, 24 },     // DwmpSetImmersiveIconic (the colour)
        { 0x40000053, false, 20, 0x4F000022, 20 },    // DwmpSetImmersiveIconicNotifyWindow
        { 0x4000006F, true, 72, 0x4F000020, 72 },     // DwmpTransitionBitmap
        { 0x40000051, true, 60, 0x4F000016, 60 },     // DwmpUpdateSharedVirtualDesktopVisual
        { 0x80000009, true, 16, 0x80000011, 12 },     // DwmFlush
    };
    for (const Case &c : c_rg)
    {
        Msg m = Make(false, c.fSync, c.id, c.cb);
        Fill(&m, c.cb);
        m.Dword(8) = c.id;
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(m.Dword(0), c.idWin7);
        CHECK_EQ(m.Length(), c.cbWin7);
        if (c.cbWin7 >= 16)
            CHECK_EQ(m.Dword(12), 0x100Cu);
        if (c.fSync)
        {
            CHECK_EQ(sync.idOriginal, c.id);
            Outbound(m.rgb, sync);
            CHECK_EQ(m.Dword(0), c.id);
        }
    }

    Msg colorization = Make(false, true, 0x40000028, 44);
    Fill(&colorization, 44);
    CHECK_EQ(Inbound(Table19041(), colorization.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(colorization.Dword(36), 0x1024u);      // the seventh parameter
    CHECK_EQ(colorization.Dword(40), 0u);           // 19041's mode, cut: Windows 7's flag, "save"

    // 10240's ids that mean something else here, and 19041's requests without a counterpart: E_NOTIMPL at once.
    const UINT c_rgNotImpl[] = {0x4000004A, 0x4000006C, 0x40000055, 0x40000079, 0x40000074, 0x80000002};
    for (UINT id : c_rgNotImpl)
    {
        Msg m = Make(false, true, id, 36);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
        CHECK_EQ(*(UINT *)(reply + c_cbHeader), id);
        CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), (LONG)0x80004001);
    }

    // dwminit's end of the session: an S_OK reply, then Windows 7's exit request (Messages10240.inl).
    Msg end = Make(false, true, 0x20000001, 8);
    CHECK_EQ(Inbound(Table19041(), end.rgb, c_pidSelf, reply, &sync, &state), ActionAnswerThenDispatch);
    CHECK_EQ(end.Dword(0), 0xF0000000u);
}

// Later servicing relays five dwmapi requests through the kernel as kernel sync requests with the client's ids: they get
// the E_NOTIMPL a client's request gets, in the reply size the client's buffer holds, never an echo.
TEST(Translate19041_KernelRelay)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    struct Case { UINT id; USHORT cb; USHORT cbReply; } c_rg[] = {
        { 0x4000004A, 32, 12 }, { 0x40000076, 28, 8 }, { 0x40000079, 28, 8 }, { 0x4000007A, 28, 8 },
        { 0x4000007E, 28, 8 },
    };
    for (const Case &c : c_rg)
    {
        Msg m = Make(true, true, c.id, c.cb);
        Fill(&m, c.cb);
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
        CHECK_EQ(DataLength(reply), c.cbReply);
        CHECK_EQ(*(UINT *)(reply + c_cbHeader), c.id);
        CHECK_EQ(*(LONG *)(reply + c_cbHeader + 4), (LONG)0x80004001);
        CHECK_EQ(*(UINT *)(reply + 0x18), 0x777u);
    }
}

// 19041's NotifySpriteDPIChange (0x40000052, 52 bytes) is OpenDWM's window DPI but for the monitor's DPI at +20.
TEST(Translate19041_WindowDpi)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    Msg m = Make(true, false, 0x40000052, 52);
    Fill(&m, 52);
    CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(m.Dword(0), 0x4F000026u);
    CHECK_EQ(m.Length(), 48);
    for (UINT off = 4; off < 20; off += 4)
        CHECK_EQ(m.Dword(off), 0x1000 + off);
    for (UINT off = 20; off < 48; off += 4)
        CHECK_EQ(m.Dword(off), 0x1000 + off + 4);
}

// Notifications Windows 7 has no counterpart for (19041's new magnifier messages among them), and
// ids Windows 7 gives another meaning: dropped.
TEST(Translate19041_Drops)
{
    struct Case { UINT id; USHORT cb; } c_rg[] = {
        { 0x4000000E, 12 }, { 0x40000017, 16 }, { 0x40000031, 4 }, { 0x40000037, 8 },
        { 0x4000003F, 24 }, { 0x40000046, 4 }, { 0x40000049, 49 },
        { 0x40000055, 12 }, { 0x40000056, 16 }, { 0x4000006A, 24 }, { 0x4000006B, 16 },
        { 0x4000006D, 16 }, { 0x4000006E, 24 }, { 0x40000070, 4 },
    };
    for (const Case &c : c_rg)
    {
        BYTE reply[Translate::c_cbMaxMessage];
        SyncState sync;
        State state = {};
        Msg m = Make(true, false, c.id, c.cb);
        CHECK(IsKnown(Table19041(), true, false, c.id, c.cb));
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
        CHECK_EQ(HandleToClose(Table19041(), m.rgb), 0ull);
    }
}

// The composition attributes: 1-22 as 10240's (8-16 up by one, 17 cloak and 19 accent OpenDWM's own); 19041's new 23-26
// have no counterpart.
TEST(Translate19041_CompositionAttribute)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    static const UINT c_rg[][2] = {{2, 2}, {7, 7}, {9, 10}, {16, 17}, {17, 0x4F}, {19, 0x50}};
    for (const auto &pair : c_rg)
    {
        Msg set = Make(true, false, 0x4000002A, 28);
        set.Dword(16) = pair[0];
        set.Dword(20) = 4;
        CHECK_EQ(Inbound(Table19041(), set.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
        CHECK_EQ(set.Dword(0), 0x40000029u);
        CHECK_EQ(set.Dword(16), pair[1]);
    }
    static const UINT c_rgNone[] = {18, 20, 23, 24, 25, 26};
    for (UINT attribute : c_rgNone)
    {
        Msg set = Make(true, false, 0x4000002A, 28);
        set.Dword(16) = attribute;
        CHECK_EQ(Inbound(Table19041(), set.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
        Msg get = Make(true, true, 0x4000002A, 28);
        get.Dword(4) = 1;
        get.Dword(16) = attribute;
        CHECK_EQ(Inbound(Table19041(), get.rgb, c_pidSelf, reply, &sync, &state), ActionAnswer);
    }
    Msg bounds = Make(true, true, 0x4000002A, 40);
    bounds.Dword(4) = 1;
    bounds.Dword(16) = 5;               // caption button bounds: dispatched, its reply gets 19041's id back
    CHECK_EQ(Inbound(Table19041(), bounds.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(sync.idOriginal, 0x4000002Au);
}

// Desktops as on 10240: the desktop window, the switch to OpenDWM's message naming it, the shell window of the shown one,
// and a freed desktop forgotten.
TEST(Translate19041_Desktops)
{
    BYTE reply[Translate::c_cbMaxMessage];
    SyncState sync;
    State state = {};
    const UINT64 c_idDefault = 0xAC7532C800000004ull, c_idWinlogon = 0xAC753A8800000003ull;
    const struct { UINT64 hwnd, idDesktop; } c_rg[] = {{0x10010, c_idDefault}, {0x1000A, c_idWinlogon}};
    for (const auto &w : c_rg)
    {
        Msg m = Make(true, false, 0x40000011, 112);
        m.Qword(4) = w.hwnd;
        m.Qword(88) = w.idDesktop;
        CHECK_EQ(Inbound(Table19041(), m.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    }
    Msg shell = Make(true, false, 0x4000000D, 20);
    shell.Qword(4) = 0x10100;
    shell.Qword(12) = c_idDefault;
    CHECK_EQ(Inbound(Table19041(), shell.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(shell.Dword(0), 0x4000000Eu);
    CHECK_EQ(shell.Length(), 12);
    CHECK_EQ(shell.Qword(4), 0x10100ull);

    Msg toSwitch = Make(true, true, 0x4000000F, 16);
    toSwitch.Dword(4) = 66;
    toSwitch.Qword(8) = c_idWinlogon;
    CHECK_EQ(Inbound(Table19041(), toSwitch.rgb, c_pidSelf, reply, &sync, &state), ActionTranslated);
    CHECK_EQ(toSwitch.Dword(0), c_idDesktopSwitch);
    CHECK_EQ(toSwitch.Qword(8), 0x1000Aull);
    CHECK_EQ(state.idShown, c_idWinlogon);
    CHECK_EQ(sync.idOriginal, 0x4000000Fu);

    Msg freed = Make(true, false, 0x40000010, 12);
    freed.Qword(4) = c_idWinlogon;
    CHECK_EQ(Inbound(Table19041(), freed.rgb, c_pidSelf, reply, &sync, &state), ActionDrop);
    CHECK_EQ(DesktopWindow(state, c_idWinlogon), 0ull);
    CHECK_EQ(state.idShown, 0ull);
}
