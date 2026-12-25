// PORT10: the K1/K6 message translator's engine (docs/win10-plan.md §2, Phase 3). See Translate.h. The tables are
// data, one file per build (Messages<build>.inl), listed in c_rgTables below.

#include "platform/Translate.h"

#include <string.h>

namespace Translate
{
namespace
{
enum Source : BYTE
{
    K = 1,  // kernel (Type & 0x8000)
    U = 2,  // user, another process (dwmapi)
};

enum Kind : BYTE
{
    A = 1,  // async (LPC_DATAGRAM)
    S = 2,  // sync (LPC_REQUEST)
    AS = 3, // either
};

// What a row does. Each is the same on every build; the rows say with which ids, sizes and offsets.
enum Op : BYTE
{
    OpRename,           // same layout: the Win7 id
    OpResize,           // the Win7 id, and the first cbWin7 bytes of the payload (the rest cleared; zero-extended)
    OpDrop,             // async: no Win7 counterpart
    OpDropHandle,       // OpDrop, for a message carrying a handle the kernel opened in this process, at offset arg
                        // (8 bytes, maybe unaligned): the caller closes it (HandleToClose)
    OpDropRegion,       // OpDrop, for a message carrying a GDI region the kernel gave this process, at offset arg (8
                        // bytes, maybe unaligned): the caller deletes it (RegionToDelete)
    OpAnswerEcho,       // sync: reply with the request unchanged (the sender waits for the reply, not its content)
    OpAnswerNotImpl,    // sync: reply E_NOTIMPL at +4 with id idWin7 and cbWin7 bytes, zeroed (no Win7 counterpart)
    OpSyncToAsync,      // sync here, async on Win7: echo reply now, then dispatch as a datagram of cbWin7 bytes
    OpAttribute,        // the composition attribute at +16: renumbered by the table's map; one Win7 lacks is dropped
                        // (async) or echoed (sync)
    OpWindowDpi,        // async: 10240's NotifySpriteDPIChange -> OpenDWM's window DPI (docs/dpi-plan.md §2.1, §4;
                        // dwmredir RedirectionCommands.h, c_uOpenDwmWindowDpi), whose layout 19041's nearly is. The
                        // scale and the frame's DPI come from the awareness, as 10240's udwm derives them
                        // (CWindowList::DPIChange 0x18002AC20, CWindowData::GetSystemMetrics 0x180017AC0)
    OpChildCreate,      // OpenDWM's ChildCreate (cbWin7 bytes): OpResize, then fDpiAware (1: a window's scale comes with
                        // its DPI message) at cbWin7 - 8, and the raw tagWND flags that the build sends at offset arg
                        // (ExStyle2) at cbWin7 - 4. A window without a
                        // parent (HWND at +4, parent at +12) is remembered as the window of the desktop whose id the
                        // build sends at offset arg2
    OpDesktopFree,      // async: the desktop whose id is at +4 is forgotten; no Win7 counterpart
    OpDesktopSwitch,    // sync: c_idDesktopSwitch, with the window of the desktop whose id is at +8 in its place; a
                        // desktop the kernel never announced is echoed
    OpShellWindowChange,// async: OpResize, for the shell window (+4) of the desktop whose id the build sends at offset
                        // arg. Every desktop's is remembered; the stack hears the shown desktop's only (and each
                        // one's while no desktop is shown yet). Another desktop's is dropped. See ShellWindowStale.
    OpSettingsChange,   // the settings-change message this process sends itself (id idWin7, cbWin7 bytes: id,
                        // HRESULT, id, flags), with the flags arg and this process as its sender; a sync one is
                        // answered S_OK first
    OpCaptureBits,      // sync: a capture of the composed screen, which keeps its id and gets Windows 7's reply as it
                        // is. Windows 7's request is the id and the build's bytes from offset arg up to the window at
                        // offset arg2. A capture of one window (a nonzero HWND there) has no Win7 counterpart: answered
                        // as OpAnswerNotImpl, with idWin7 and cbWin7 the reply's
    OpExcise,           // the Win7 id; the payload loses the arg2 bytes at offset arg (the bytes after them move down),
                        // then is cbWin7 bytes long (truncated, or zero-extended)
    OpSprite,           // OpExcise, then the sprite flags (_DWMREDIR_SPRITEFLAGS) at offset arg3 of the Win7 payload
                        // renumbered by the table's sprite flag map (the build's bit n -> Windows 7's); a bit the map
                        // has no counterpart for is cleared
    OpMagnifierTextures,// the Win7 id; Windows 7's texture list (docs/magnifier-plan.md §3: the header at +16, then
                        // 24-byte entries from +32, cbWin7 bytes in all) from the build's entries, which start at offset
                        // arg, arg2 bytes apart, and keep their first 24 bytes; the count at +16 is clamped to the
                        // entries the message holds. A list with an entry whose later bytes are set (10240: a stereo
                        // eye) has no Win7 counterpart: dropped
    OpVisRgn,           // async visible-region update (19041 UpdateVisRgn / UpdateLargeVisRgn): when the region type
                        // DWORD at offset arg equals arg2 (window clip region, hrgnClip) and, if chunked (arg4 != 0:
                        // iFirst at arg4, cTotal at arg4 + 4, cChunk at arg4 + 12), this is the final chunk
                        // (iFirst + cChunk == cTotal), becomes idWin7 (ChildClipRgnChange) resized to cbWin7 bytes
                        // (keeping hwnd at +4). A final chunk of type 0 or 1 (the visible region of the window's topmost
                        // or bottom DirectComposition target) becomes OpenDWM's c_idTargetRgnChange, with the region's
                        // rectangles when the message has them all. Anything else is dropped. If arg3 != 0,
                        // RegionToDelete returns the 8-byte GDI HRGN at offset arg3 so the caller always deletes it.
};

const USHORT c_cbAny = 0;   // a variable size (the composition attribute) or a size not checked here

struct Row
{
    BYTE source;
    BYTE kind;
    UINT id;            // the build's
    USHORT cb;          // the build's DataLength, or c_cbAny
    UINT idWin7;        // the Win7 id (OpAnswerNotImpl, OpCaptureBits: the reply's id)
    USHORT cbWin7;      // the Win7 DataLength (OpResize*, OpSyncToAsync; OpAnswerNotImpl, OpCaptureBits: the reply's),
                        // else unused
    BYTE op;
    USHORT arg;         // OpChildCreate: the offset of the raw window flags; OpSettingsChange: flags;
                        // OpShellWindowChange: the offset of the desktop id; OpDropHandle, OpDropRegion: the offset
                        // of the handle;
                        // OpCaptureBits: the offset of the fields Windows 7's request has after its id; OpExcise,
                        // OpSprite: the offset of the bytes cut; OpMagnifierTextures: the offset of the first entry;
                        // OpVisRgn: the offset of the region type DWORD
    USHORT arg2;        // OpChildCreate: the offset of the desktop id; OpSettingsChange: the offset of the user's
                        // preferences key, with the policy key 8 bytes after it (0: the message closes the keys);
                        // OpCaptureBits: the offset of the window, which follows those fields; OpExcise, OpSprite: how
                        // many bytes are cut; OpMagnifierTextures: the build's entry size; OpVisRgn: the region type
                        // value that maps to ChildClipRgnChange
    USHORT arg3;        // OpSprite: the offset of the sprite flags; OpVisRgn: optional offset of a GDI HRGN to delete (0: none)
    USHORT arg4;        // OpSprite: optional offset of a resize SynchronizationObject handle (0: none); OpVisRgn:
                        // optional offset of chunk fields {iFirst (+0), cTotal (+4), ..., cChunk (+12)} (0: single message)
};

// OpenDWM's own message (dwmredir RedirectionCommands.h, c_uOpenDwmTargetRgnChange): {id, hwnd +4, fTopmost +12,
// cRects +16, the rectangles}; c_cRectsNone rectangles: not given.
const UINT c_idTargetRgnChange = 0x4F000027;
const ULONG c_offTargetRgnRects = 20;
const UINT c_cRectsNone = ~0u;

// In a sprite flag map: the build's bit has no Windows 7 counterpart, and is cleared as one past the map's end is.
const BYTE c_spriteBitNone = 0xFF;

// ---- The tables: one file per build ---------------------------------------------------------------------------------
#include "platform/Messages10240.inl"
#include "platform/Messages19041.inl"
}

struct Table
{
    DWORD minBuild;
    DWORD maxBuild;
    const Row *pRows;
    UINT cRows;
    const BYTE *pAttributes;    // the build's composition attribute -> Windows 7's, by index
    UINT cAttributes;
    const BYTE *pSpriteBits;    // the build's sprite flag bit -> Windows 7's, by bit number (OpSprite)
    UINT cSpriteBits;
};

namespace
{
// Each build's table, with the builds it was read from. A build is added here with its Messages<build>.inl.
const Table c_rgTables[] =
{
    { 10240, 10240, c_rgMessages10240, ARRAYSIZE(c_rgMessages10240), c_rgAttributes10240, ARRAYSIZE(c_rgAttributes10240),
      nullptr, 0 },
    { 19041, 19045, c_rgMessages19041, ARRAYSIZE(c_rgMessages19041), c_rgAttributes19041, ARRAYSIZE(c_rgAttributes19041),
      c_rgSpriteBits19041, ARRAYSIZE(c_rgSpriteBits19041) },
};

const USHORT LPC_REQUEST = 1, LPC_DATAGRAM = 3;
const LONG c_hrNotImpl = (LONG)0x80004001;

// Windows 7's magnifier texture list (udwm MILCMD_DWM_MAGNIFIER_SETTEXTURES: the id, the window at +8, then
// MAGN_ADAPTERTEXTURES): its count, and its entries {shared handle, adapter LUID, HMONITOR}.
const ULONG c_offTextureCountWin7 = 16;
const ULONG c_offTexturesWin7 = 32;
const ULONG c_cbTextureWin7 = 24;

void SetDataLength(BYTE *pMsg, USHORT cb)
{
    ((USHORT *)pMsg)[0] = cb;
    ((USHORT *)pMsg)[1] = (USHORT)(cb + c_cbHeader);
}

const Row *Find(const Table *pTable, BYTE source, bool fSync, UINT id)
{
    if (!pTable)
        return nullptr;
    for (UINT i = 0; i < pTable->cRows; ++i)
    {
        const Row &row = pTable->pRows[i];
        if (row.source == source && row.id == id && (row.kind & (fSync ? S : A)))
            return &row;
    }
    return nullptr;
}

ULONG Clamp(ULONG cb) { return cb > c_cbMaxMessage - c_cbHeader ? c_cbMaxMessage - c_cbHeader : cb; }

void Echo(const BYTE *pMsg, BYTE *pReply)
{
    memcpy(pReply, pMsg, c_cbHeader + Clamp(DataLength(pMsg)));
}

// A sync request answered here: E_NOTIMPL at +4, cb bytes (at least the id and the HRESULT) with the rest zeroed, the
// reply id idReply (0: the request's). Promptly, so no sender blocks (CLAUDE.md, Windows 10 rule 8).
void AnswerNotImpl(const BYTE *pMsg, UINT idReply, ULONG cb, BYTE *pReply)
{
    cb = Clamp(cb < 8 ? 8 : cb);
    memcpy(pReply, pMsg, c_cbHeader + 4);
    memset(pReply + c_cbHeader + 4, 0, cb - 4);
    if (idReply)
        *(UINT *)(pReply + c_cbHeader) = idReply;
    *(LONG *)(pReply + c_cbHeader + 4) = c_hrNotImpl;
    SetDataLength(pReply, (USHORT)cb);
}

// The payload becomes cbNew bytes long: a longer one loses its tail (cleared, so no stale bytes follow the Win7
// form), a shorter one is zero-extended.
void Resize(BYTE *pMsg, ULONG cb, ULONG cbNew)
{
    BYTE *pData = pMsg + c_cbHeader;
    cb = Clamp(cb);
    cbNew = Clamp(cbNew);
    if (cbNew < cb)
        memset(pData + cbNew, 0, cb - cbNew);
    else
        memset(pData + cb, 0, cbNew - cb);
    SetDataLength(pMsg, (USHORT)cbNew);
}
}

namespace
{
// The desktop's slot, taken for it if it has none; nullptr for no id and for a seventeenth desktop (which is not
// remembered: a switch to it is echoed).
State::Desktop *DesktopSlot(State *pState, ULONGLONG id)
{
    if (!id)
        return nullptr;
    State::Desktop *pFree = nullptr;
    for (State::Desktop &desktop : pState->rgDesktops)
    {
        if (desktop.id == id)
            return &desktop;
        if (!desktop.id && !pFree)
            pFree = &desktop;
    }
    if (pFree)
    {
        pFree->id = id;
        pFree->hwnd = pFree->hwndShell = 0;
    }
    return pFree;
}

void RememberDesktop(State *pState, ULONGLONG id, ULONGLONG hwnd)
{
    if (State::Desktop *pDesktop = DesktopSlot(pState, id))
        pDesktop->hwnd = hwnd;
}

void ForgetDesktop(State *pState, ULONGLONG id)
{
    for (State::Desktop &desktop : pState->rgDesktops)
    {
        if (desktop.id == id)
            desktop.id = desktop.hwnd = desktop.hwndShell = 0;
    }
    if (pState->idShown == id)
        pState->idShown = 0;
}

const Row *FindOp(const Table *pTable, BYTE op)
{
    if (!pTable)
        return nullptr;
    for (UINT i = 0; i < pTable->cRows; ++i)
    {
        if (pTable->pRows[i].op == op)
            return &pTable->pRows[i];
    }
    return nullptr;
}
}

namespace
{
ULONGLONG ShownShellWindow(const State &state)
{
    for (const State::Desktop &desktop : state.rgDesktops)
    {
        if (desktop.id == state.idShown)
            return desktop.hwndShell;
    }
    return 0;
}
}

bool ShellWindowStale(const Table *pTable, State *pState, BYTE *pData, USHORT *pcb)
{
    const Row *pRow = FindOp(pTable, OpShellWindowChange);
    if (!pRow || pRow->cbWin7 < 12 || !pState->idShown || pState->fShellInFlight)
        return false;
    ULONGLONG hwndShell = ShownShellWindow(*pState);
    if (pState->fShellTold && pState->hwndShellTold == hwndShell)
        return false;
    pState->fShellInFlight = true;
    USHORT cb = (USHORT)Clamp(pRow->cbWin7);
    memset(pData, 0, cb);
    *(UINT *)pData = pRow->idWin7;
    *(ULONGLONG *)(pData + 4) = hwndShell;
    *pcb = cb;
    return true;
}

Action Injected(const Table *pTable, const BYTE *pMsg, State *pState)
{
    const Row *pRow = FindOp(pTable, OpShellWindowChange);
    if (!pRow || DataLength(pMsg) < 12 || MessageIdOf(pMsg) != pRow->idWin7)
        return ActionPass;
    pState->fShellInFlight = false;
    ULONGLONG hwndShell = *(const ULONGLONG *)(pMsg + c_cbHeader + 4);
    if (!pState->idShown || hwndShell != ShownShellWindow(*pState) ||
        (pState->fShellTold && pState->hwndShellTold == hwndShell))
        return ActionDrop;
    pState->fShellTold = true;
    pState->hwndShellTold = hwndShell;
    return ActionPass;
}

ULONGLONG DesktopWindow(const State &state, ULONGLONG idDesktop)
{
    if (!idDesktop)
        return 0;
    for (const State::Desktop &desktop : state.rgDesktops)
    {
        if (desktop.id == idDesktop)
            return desktop.hwnd;
    }
    return 0;
}

const Table *TableForBuild(DWORD build)
{
    for (const Table &table : c_rgTables)
    {
        if (build >= table.minBuild && build <= table.maxBuild)
            return &table;
    }
    return nullptr;
}

bool MapAttribute(const Table *pTable, UINT attribute, UINT *pAttributeWin7)
{
    if (!pTable || attribute >= pTable->cAttributes || pTable->pAttributes[attribute] == c_attributeNone)
        return false;
    *pAttributeWin7 = pTable->pAttributes[attribute];
    return true;
}

bool IsKnown(const Table *pTable, bool fKernel, bool fSync, UINT id, USHORT cb)
{
    const Row *pRow = Find(pTable, fKernel ? K : U, fSync, id);
    return pRow && (pRow->cb == c_cbAny || pRow->cb == cb);
}

Action Classify(const Table *pTable, bool fKernel, bool fSync, UINT id, UINT *pidWin7)
{
    *pidWin7 = 0;
    const Row *pRow = Find(pTable, fKernel ? K : U, fSync, id);
    if (!pRow)
        return fSync ? ActionAnswer : ActionDrop;
    switch (pRow->op)
    {
    case OpDrop:
    case OpDropHandle:
    case OpDropRegion:
    case OpDesktopFree:
        return ActionDrop;
    case OpAnswerEcho:
    case OpAnswerNotImpl:
        return ActionAnswer;
    case OpSyncToAsync:
        *pidWin7 = pRow->idWin7;
        return ActionAnswerThenDispatch;
    case OpSettingsChange:
        *pidWin7 = pRow->idWin7;
        return fSync ? ActionAnswerThenDispatch : ActionTranslated;
    case OpCaptureBits:
        *pidWin7 = pRow->id;
        return ActionTranslated;
    default:
        *pidWin7 = pRow->idWin7;
        return ActionTranslated;
    }
}

namespace
{
// Whether a message of cb bytes has every field its row's op reads, and the row's Windows 7 form room for those it
// writes. Not so is a table error.
bool Fits(const Row &row, ULONG cb, bool fSync)
{
    const ULONG cbData = Clamp(cb);
    switch (row.op)
    {
    case OpDropHandle:
    case OpDropRegion:
        return !fSync && cb >= row.arg + 8u;
    case OpWindowDpi:
        return cb == 40 && row.cbWin7 == 48;
    case OpChildCreate:
        return cb >= 20 && cb >= row.arg + 4u && cb >= row.arg2 + 8u && row.cbWin7 >= 8;
    case OpDesktopFree:
        return cb >= 12;
    case OpDesktopSwitch:
        return cb == 16;
    case OpShellWindowChange:
        return cb >= 12 && cb >= row.arg + 8u && row.cbWin7 >= 12;
    case OpSettingsChange:
        return cb >= 8 && row.cbWin7 == 16;
    case OpCaptureBits:
        return row.arg >= 4 && row.arg2 >= row.arg && cb >= row.arg2 + 8u;
    case OpExcise:
        return row.arg >= 4 && cbData >= (ULONG)row.arg + row.arg2;
    case OpMagnifierTextures:
        return row.arg >= c_offTexturesWin7 && row.arg2 >= c_cbTextureWin7 && cbData >= row.arg &&
               row.cbWin7 >= c_offTexturesWin7;
    case OpVisRgn:
        return !fSync && cb >= 12 && row.cbWin7 >= 12 && cbData >= (ULONG)row.arg + 4u &&
               (!row.arg3 || cbData >= (ULONG)row.arg3 + 8u) && (!row.arg4 || cbData >= (ULONG)row.arg4 + 16u);
    default:
        return true;
    }
}

// A message being translated, by its row.
struct Message
{
    const Table *pTable;
    const Row &row;
    BYTE *pMsg;
    BYTE *pData;        // the payload
    ULONG cb;           // its length
    bool fSync;
    BYTE *pReply;

    // The payload becomes the row's Windows 7 form: its first cbWin7 bytes and its id.
    void MakeWin7()
    {
        Resize(pMsg, cb, row.cbWin7);
        SetId();
    }
    void SetId() { *reinterpret_cast<UINT *>(pData) = row.idWin7; }

    Action AnswerWithEcho()
    {
        Echo(pMsg, pReply);
        return ActionAnswer;
    }
    Action AnswerWithNotImpl()
    {
        AnswerNotImpl(pMsg, row.idWin7, row.cbWin7, pReply);
        return ActionAnswer;
    }
};

// Each op, as enum Op describes it.
Action SyncToAsync(Message &m)
{
    Echo(m.pMsg, m.pReply);
    m.MakeWin7();
    ((USHORT *)m.pMsg)[2] = (USHORT)((LpcType(m.pMsg) & 0x8000) | LPC_DATAGRAM);
    return ActionAnswerThenDispatch;
}

Action Attribute(Message &m)
{
    // MILCMD_DWM_WINDOWATTRIBUTE: id, uFirst, hwnd (+8), attribute (+16), data size (+20), data (+24).
    if (m.cb >= 20)
    {
        UINT attributeWin7 = 0;
        if (!MapAttribute(m.pTable, *(const UINT *)(m.pData + 16), &attributeWin7))
            return m.fSync ? m.AnswerWithEcho() : ActionDrop;
        *(UINT *)(m.pData + 16) = attributeWin7;
    }
    m.SetId();
    return ActionTranslated;
}

Action DesktopSwitch(Message &m, State *pState)
{
    const ULONGLONG idDesktop = *(const ULONGLONG *)(m.pData + 8);
    const ULONGLONG hwnd = DesktopWindow(*pState, idDesktop);
    if (!hwnd)
        return m.AnswerWithEcho();
    pState->idShown = idDesktop;
    *(ULONGLONG *)(m.pData + 8) = hwnd;
    m.SetId();
    return ActionTranslated;
}

Action ShellWindowChange(Message &m, State *pState)
{
    const ULONGLONG hwndShell = *(const ULONGLONG *)(m.pData + 4);
    const ULONGLONG idDesktop = *(const ULONGLONG *)(m.pData + m.row.arg);
    if (State::Desktop *pDesktop = DesktopSlot(pState, idDesktop))
        pDesktop->hwndShell = hwndShell;
    if (pState->idShown && pState->idShown != idDesktop)
        return ActionDrop;
    pState->fShellTold = true;
    pState->hwndShellTold = hwndShell;
    m.MakeWin7();
    return ActionTranslated;
}

Action SettingsChange(Message &m, DWORD pidSelf)
{
    if (m.fSync)
    {
        Echo(m.pMsg, m.pReply);
        *(LONG *)(m.pReply + c_cbHeader + 4) = 0;
        ((USHORT *)m.pMsg)[2] = (USHORT)LPC_DATAGRAM;
    }
    m.MakeWin7();
    *(ULONG_PTR *)(m.pMsg + 8) = pidSelf;
    UINT *pu = (UINT *)m.pData;
    pu[1] = 0;
    pu[2] = m.row.idWin7;
    pu[3] = m.row.arg;
    return m.fSync ? ActionAnswerThenDispatch : ActionTranslated;
}

Action ChildCreate(Message &m, State *pState)
{
    const Row &row = m.row;
    if (!*(const ULONGLONG *)(m.pData + 12))
        RememberDesktop(pState, *(const ULONGLONG *)(m.pData + row.arg2), *(const ULONGLONG *)(m.pData + 4));
    const UINT flags = *(const UINT *)(m.pData + row.arg);
    m.MakeWin7();
    *(UINT *)(m.pData + row.cbWin7 - 8) = 1;
    *(UINT *)(m.pData + row.cbWin7 - 4) = flags;
    return ActionTranslated;
}

Action WindowDpi(Message &m, const State &state)
{
    BYTE *pData = m.pData;
    const UINT awareness = *(const UINT *)(pData + 12);     // PROCESS_DPI_AWARENESS
    const UINT dpiMonitor = *(const UINT *)(pData + 16);
    const UINT dpiSystem = state.dpiSystem ? state.dpiSystem : 96;
    BYTE origins[16];
    memcpy(origins, pData + 20, sizeof(origins));
    const BOOL fNonClientScaling = *(const BOOL *)(pData + 36);
    const UINT dpiWindow = awareness == 0 ? 96 : awareness == 1 ? dpiSystem : 0;
    const double scale = dpiWindow ? (double)dpiMonitor / (double)dpiWindow : 1.0;
    m.MakeWin7();
    memcpy(pData + 12, &scale, sizeof(scale));
    *(UINT *)(pData + 20) = awareness >= 2 && !fNonClientScaling ? dpiSystem : dpiMonitor;
    memcpy(pData + 24, origins, sizeof(origins));
    *(UINT *)(pData + 40) = dpiWindow;
    *(UINT *)(pData + 44) = 0;
    return ActionTranslated;
}

// The id stays, so Outbound has nothing to rename.
Action CaptureBits(Message &m)
{
    const Row &row = m.row;
    if (*(const ULONGLONG *)(m.pData + row.arg2))
        return m.AnswerWithNotImpl();
    memmove(m.pData + 4, m.pData + row.arg, row.arg2 - row.arg);
    Resize(m.pMsg, m.cb, 4 + row.arg2 - row.arg);
    return ActionTranslated;
}

Action Excise(Message &m)
{
    const Row &row = m.row;
    const ULONG cbIn = Clamp(m.cb);
    const ULONG offTail = (ULONG)row.arg + row.arg2;
    memmove(m.pData + row.arg, m.pData + offTail, cbIn - offTail);
    memset(m.pData + cbIn - row.arg2, 0, row.arg2);
    Resize(m.pMsg, cbIn - row.arg2, row.cbWin7);
    m.SetId();
    return ActionTranslated;
}

Action Sprite(Message &m)
{
    Excise(m);
    UINT *pFlags = (UINT *)(m.pData + m.row.arg3);
    UINT flagsWin7 = 0;
    for (UINT bit = 0; bit < m.pTable->cSpriteBits && bit < 32; ++bit)
    {
        const BYTE bitWin7 = m.pTable->pSpriteBits[bit];
        if ((*pFlags & (1u << bit)) && bitWin7 < 32)
            flagsWin7 |= 1u << bitWin7;
    }
    *pFlags = flagsWin7;
    return ActionTranslated;
}

Action MagnifierTextures(Message &m)
{
    const Row &row = m.row;
    const ULONG cbIn = Clamp(m.cb);
    const ULONG cbWin7 = Clamp(row.cbWin7);
    const UINT cMax = (UINT)((cbIn - row.arg) / row.arg2);
    const UINT cMaxWin7 = (UINT)((cbWin7 - c_offTexturesWin7) / c_cbTextureWin7);
    UINT *pcTextures = (UINT *)(m.pData + c_offTextureCountWin7);
    UINT cTextures = *pcTextures;
    if (cTextures > cMax)
        cTextures = cMax;
    if (cTextures > cMaxWin7)
        cTextures = cMaxWin7;
    for (UINT i = 0; i < cTextures; ++i)
    {
        const BYTE *pEntry = m.pData + row.arg + i * row.arg2;
        for (UINT ib = c_cbTextureWin7; ib < row.arg2; ++ib)
        {
            if (pEntry[ib])
                return ActionDrop;
        }
    }
    // Each entry moves down to its Win7 place, which never reaches past its own start in the build's form nor into the
    // next entry's (arg >= 32, arg2 >= 24).
    for (UINT i = 0; i < cTextures; ++i)
        memmove(m.pData + c_offTexturesWin7 + i * c_cbTextureWin7, m.pData + row.arg + i * row.arg2, c_cbTextureWin7);
    const ULONG cbUsed = c_offTexturesWin7 + cTextures * c_cbTextureWin7;
    memset(m.pData + cbUsed, 0, cbIn - cbUsed);
    *pcTextures = cTextures;
    m.MakeWin7();
    return ActionTranslated;
}

Action VisRgn(Message &m)
{
    const Row &row = m.row;
    const UINT uType = *(const UINT *)(m.pData + row.arg);
    if (uType != row.arg2 && uType > 1)
        return ActionDrop;
    UINT cRects = c_cRectsNone;
    if (row.arg4)
    {
        const UINT iFirst = *(const UINT *)(m.pData + row.arg4);
        const UINT cTotal = *(const UINT *)(m.pData + row.arg4 + 4);
        const UINT cChunk = *(const UINT *)(m.pData + row.arg4 + 12);
        if ((ULONGLONG)iFirst + cChunk != cTotal)
            return ActionDrop;
        if (!iFirst && row.arg4 + 16u + (ULONGLONG)cChunk * sizeof(RECT) <= Clamp(m.cb))
            cRects = cChunk;
    }
    if (uType == row.arg2)
    {
        m.MakeWin7();
        return ActionTranslated;
    }
    const ULONG cbRects = cRects == c_cRectsNone ? 0 : cRects * sizeof(RECT);
    memmove(m.pData + c_offTargetRgnRects, m.pData + row.arg4 + 16, cbRects);
    Resize(m.pMsg, m.cb, c_offTargetRgnRects + cbRects);
    *(UINT *)m.pData = c_idTargetRgnChange;
    *(UINT *)(m.pData + 12) = uType == 0;
    *(UINT *)(m.pData + 16) = cRects;
    return ActionTranslated;
}

Action Apply(Message &m, DWORD pidSelf, State *pState)
{
    switch (m.row.op)
    {
    case OpDrop:
    case OpDropHandle:
    case OpDropRegion:
        return ActionDrop;
    case OpDesktopFree:
        ForgetDesktop(pState, *(const ULONGLONG *)(m.pData + 4));
        return ActionDrop;
    case OpAnswerEcho:
        return m.AnswerWithEcho();
    case OpAnswerNotImpl:
        return m.AnswerWithNotImpl();
    case OpResize:
        m.MakeWin7();
        return ActionTranslated;
    case OpSyncToAsync:
        return SyncToAsync(m);
    case OpAttribute:
        return Attribute(m);
    case OpDesktopSwitch:
        return DesktopSwitch(m, pState);
    case OpShellWindowChange:
        return ShellWindowChange(m, pState);
    case OpSettingsChange:
        return SettingsChange(m, pidSelf);
    case OpChildCreate:
        return ChildCreate(m, pState);
    case OpWindowDpi:
        return WindowDpi(m, *pState);
    case OpCaptureBits:
        return CaptureBits(m);
    case OpExcise:
        return Excise(m);
    case OpSprite:
        return Sprite(m);
    case OpMagnifierTextures:
        return MagnifierTextures(m);
    case OpVisRgn:
        return VisRgn(m);
    default:    // OpRename
        m.SetId();
        return ActionTranslated;
    }
}
}

Action Inbound(const Table *pTable, BYTE *pMsg, DWORD pidSelf, BYTE *pReply, SyncState *pSync, State *pState)
{
    pSync->idOriginal = pSync->idTranslated = 0;
    const USHORT type = LpcType(pMsg) & 0x7FFF;
    if (type != LPC_REQUEST && type != LPC_DATAGRAM)
        return ActionPass;
    const bool fKernel = IsKernel(pMsg);
    const bool fSync = type == LPC_REQUEST;
    if (!fKernel && *(const ULONG_PTR *)(pMsg + 8) == pidSelf)
        return ActionPass;  // our own dwm.exe and udwm speak Win7
    const ULONG cb = DataLength(pMsg);
    if (cb < 4)
    {
        // Too short to carry an id. A sync one still gets its reply, so that no sender blocks.
        if (!fSync)
            return ActionDrop;
        Echo(pMsg, pReply);
        return ActionAnswer;
    }

    const UINT id = MessageIdOf(pMsg);
    const Row *pRow = Find(pTable, fKernel ? K : U, fSync, id);
    if (!pRow || (pRow->cb != c_cbAny && pRow->cb != cb) || !Fits(*pRow, cb, fSync))
    {
        // Unknown, or of a size the table does not know.
        if (!fSync)
            return ActionDrop;
        if (fKernel)
            Echo(pMsg, pReply);
        else
            AnswerNotImpl(pMsg, 0, 8, pReply);
        return ActionAnswer;
    }

    Message message = {pTable, *pRow, pMsg, pMsg + c_cbHeader, cb, fSync, pReply};
    const Action action = Apply(message, pidSelf, pState);
    if (action == ActionTranslated && fSync && pRow->op != OpCaptureBits)
    {
        pSync->idOriginal = id;
        pSync->idTranslated = pRow->idWin7;
    }
    return action;
}

UserKeysChange UserKeysOf(const Table *pTable, const BYTE *pMsg, DWORD pidSelf, ULONGLONG *phkeyPreferences,
                          ULONGLONG *phkeyPolicies)
{
    *phkeyPreferences = *phkeyPolicies = 0;
    USHORT type = LpcType(pMsg) & 0x7FFF;
    if ((type != LPC_REQUEST && type != LPC_DATAGRAM) || IsKernel(pMsg) || DataLength(pMsg) < 8 ||
        *(const ULONG_PTR *)(pMsg + 8) == pidSelf)
        return UserKeysUnchanged;
    const Row *pRow = Find(pTable, U, type == LPC_REQUEST, MessageIdOf(pMsg));
    if (!pRow || pRow->op != OpSettingsChange || (pRow->cb != c_cbAny && pRow->cb != DataLength(pMsg)))
        return UserKeysUnchanged;
    if (!pRow->arg2)
        return UserKeysClosed;
    if (Clamp(DataLength(pMsg)) < pRow->arg2 + 16u)
        return UserKeysUnchanged;
    *phkeyPreferences = *(const ULONGLONG *)(pMsg + c_cbHeader + pRow->arg2);
    *phkeyPolicies = *(const ULONGLONG *)(pMsg + c_cbHeader + pRow->arg2 + 8);
    return UserKeysHandedOver;
}

namespace
{
// The handle an OpDropHandle or OpDropRegion row's message carries (op names which), or 0.
ULONGLONG DroppedHandle(const Table *pTable, const BYTE *pMsg, BYTE op)
{
    USHORT type = LpcType(pMsg) & 0x7FFF;
    ULONG cb = DataLength(pMsg);
    if (type != LPC_DATAGRAM || !IsKernel(pMsg) || cb < 4)
        return 0;
    const Row *pRow = Find(pTable, K, false, MessageIdOf(pMsg));
    if (!pRow || pRow->op != op || (pRow->cb != c_cbAny && pRow->cb != cb) || Clamp(cb) < pRow->arg + 8u)
        return 0;
    ULONGLONG handle;
    memcpy(&handle, pMsg + c_cbHeader + pRow->arg, sizeof(handle));
    return handle;
}
}

ULONGLONG HandleToClose(const Table *pTable, const BYTE *pMsg)
{
    return DroppedHandle(pTable, pMsg, OpDropHandle);
}

ULONGLONG RegionToDelete(const Table *pTable, const BYTE *pMsg)
{
    USHORT type = LpcType(pMsg) & 0x7FFF;
    ULONG cb = DataLength(pMsg);
    if (type != LPC_DATAGRAM || !IsKernel(pMsg) || cb < 4)
        return 0;
    const Row *pRow = Find(pTable, K, false, MessageIdOf(pMsg));
    if (!pRow || (pRow->cb != c_cbAny && pRow->cb != cb))
        return 0;
    USHORT off = 0;
    if (pRow->op == OpDropRegion)
        off = pRow->arg;
    else if (pRow->op == OpVisRgn && pRow->arg3)
        off = pRow->arg3;
    else
        return 0;
    if (Clamp(cb) < off + 8u)
        return 0;
    ULONGLONG handle;
    memcpy(&handle, pMsg + c_cbHeader + off, sizeof(handle));
    return handle;
}

ULONGLONG ResizeSyncOf(const Table *pTable, const BYTE *pMsg, ULONGLONG *phsprite)
{
    if (phsprite)
        *phsprite = 0;
    USHORT type = LpcType(pMsg) & 0x7FFF;
    ULONG cb = DataLength(pMsg);
    if (type != LPC_DATAGRAM || !IsKernel(pMsg) || cb < 12)
        return 0;
    const Row *pRow = Find(pTable, K, false, MessageIdOf(pMsg));
    if (!pRow || pRow->op != OpSprite || !pRow->arg4 || (pRow->cb != c_cbAny && pRow->cb != cb) ||
        Clamp(cb) < pRow->arg4 + 8u)
    {
        return 0;
    }
    ULONGLONG hSync = 0;
    memcpy(&hSync, pMsg + c_cbHeader + pRow->arg4, sizeof(hSync));
    if (hSync && phsprite)
        memcpy(phsprite, pMsg + c_cbHeader + 4, sizeof(*phsprite));
    return hSync;
}

void Outbound(BYTE *pReply, const SyncState &sync)
{
    if (!sync.idOriginal || DataLength(pReply) < 4)
        return;
    UINT *pid = (UINT *)(pReply + c_cbHeader);
    if (*pid == sync.idTranslated)
        *pid = sync.idOriginal;
}
}
