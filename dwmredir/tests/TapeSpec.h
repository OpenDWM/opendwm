#pragma once

// The format of a session tape (docs/plan.md, "Testing"), shared by the recording proxy (tools/vmprobe/dwmtape.cpp) and
// the replayer (tests/TapeReplay.cpp). A tape is one ordered file of everything that crossed dwmredir's boundary.
//
// File: TapeHeader, then records. Each record: TapeRecord, argc UINT64 arguments, then cBlobs of TapeBlob + bytes.
// Records of one thread are in that thread's order, and the file order between threads is the order of a global lock.

#include <windows.h>

const DWORD c_dwTapeMagic = 0x45504154;     // 'TAPE'
const DWORD c_dwTapeVersion = 1;

struct TapeHeader
{
    DWORD dwMagic;
    DWORD dwVersion;
    UINT64 uBase;       // where dwmredir_orig.dll was loaded
    DWORD pid;
    DWORD dwReserved;
};

enum TapeRecordType : DWORD
{
    TapeImport = 1,         // id: index in g_rgTapeImports; written after the call returns
    TapeExportBegin = 2,    // id: TapeExport
    TapeExportEnd = 3,
    TapeClientBegin = 4,    // id: IDwmRedirectionClient slot, or c_iTapeBackChannelCallback
    TapeClientEnd = 5,
    TapeGetterBegin = 6,    // id: slot of IDwmWindow, or 40 + slot of IDwmRedirectionManager
    TapeGetterEnd = 7,
    TapeHeldReply = 8,      // a reply sent through the wrapped IPortMessage
    TapeReaderRow = 9,      // the feedback reader's GetReadPointer: the row, in a blob
    // Layer 7: the shared surface ring's rows. Tapes without them still replay.
    TapeFlipChainInit = 10, // after the SyncFlush that ran an InitializeSharedHandleDataObjects (opcode 93): what dwmcore wrote through
                            // the command's pointers. uReturn: its reader of the flip chain's row (0: none). Blobs c_iBlobCounters, c_iBlobInitHr
    TapeFlipChainRow = 11,  // a call on that reader. id 1 GetReadPointer: args[0] the wait flag, blobs c_iBlobFlipChainRow and c_iBlobEntries;
                            // id 2 ReleaseReadPointer. uReturn: the result
    // Layer 8: the other sync flip chain commands. Tapes without them still replay.
    TapeFlushOut = 12,      // after the SyncFlush that ran a SetPresentParameters (opcode 96) or GetCompositionTimingInfo (97): what dwmcore
                            // wrote through the command's pointers. id: the opcode. 96: blobs c_iBlobBufferCount, c_iBlobInitHr. 97: uReturn
                            // its reader of the flip chain's timing row (0: none), blob c_iBlobInitHr
    TapeTimingRow = 13,     // a call on that reader. id 1 GetReadPointer: args[0] the wait flag, blob c_iBlobTimingRow; id 2 ReleaseReadPointer
};

struct TapeRecord
{
    DWORD cbRecord;     // all of it, this header included
    DWORD type;         // TapeRecordType
    DWORD id;
    DWORD tid;
    DWORD seq;
    DWORD argc;
    DWORD cBlobs;
    DWORD dwLastError;
    UINT64 uReturn;
};

struct TapeBlob
{
    DWORD iArg;         // which argument it belongs to; c_iBlob* for the special ones
    DWORD kind;         // 'i' read before the call, 'o' after it
    DWORD cb;
    DWORD dwReserved;
};

const DWORD c_iBlobMessage = 100;       // the port message
const DWORD c_iBlobView = 101;          // REMOTE_PORT_VIEW
const DWORD c_iBlobViewData = 102;      // what its ViewBase points at (up to c_cbTapeMaxView)
const DWORD c_iBlobCompositionData = 103;   // what GetWindowCompositionAttribute's { attribute, pData, cb } points at
const DWORD c_iBlobCounters = 104;      // TapeFlipChainInit: the 24-byte SharedBufferDataDwm dwmcore fills
const DWORD c_iBlobInitHr = 105;        // TapeFlipChainInit: the command's result
const DWORD c_iBlobFlipChainRow = 106;  // TapeFlipChainRow: SharedBufferDataFlipChain, c_cbFlipChainRow bytes
const DWORD c_iBlobEntries = 107;       // TapeFlipChainRow: its entries, c_cbFlipChainEntry each
const DWORD c_iBlobBufferCount = 108;   // TapeFlushOut 96: the buffer count dwmcore wrote back
const DWORD c_iBlobTimingRow = 109;     // TapeTimingRow: _DWM_TIMING_INFO_EX, c_cbTimingRow bytes
const DWORD c_opSetPresentParameters = 96;      // MILCMD_FLIPCHAIN_SETPRESENTPARAMETERS, 64 bytes, pointers from +0x30
const DWORD c_opGetCompositionTimingInfo = 97;  // MILCMD_FLIPCHAIN_GETCOMPOSITIONTIMINGINFO, 24 bytes, pointers from +0x08
const DWORD c_cbFlipChainRow = 0x68;
const DWORD c_cbFlipChainEntry = 88;
const DWORD c_opInitializeSharedDataObjects = 93;   // MILCMD_FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS, 64 bytes, pointers from +0x20
const DWORD c_cbTapeMaxView = 4096;
const DWORD c_cbTapeMaxPortMessage = 0x228;
const DWORD c_iTapeBackChannelCallback = 35;
const DWORD c_cIDwmWindowSlots = 40;
const DWORD c_cClientSlots = 35;
const DWORD c_cbTimingRow = 0x13C;

const int c_cTapeMaxBlobs = 3;

// A pointed-at buffer of a call: fixed size cb, or the value of argument iSizeArg (times cbUnit) when iSizeArg >= 0.
struct TapeBlobSpec
{
    signed char iArg;       // -1: none
    char kind;              // 'i', 'o'
    signed char iSizeArg;
    unsigned char cbUnit;
    USHORT cb;
};

struct TapeCallSpec
{
    const char *pszDll;
    const char *pszName;    // or "#1553"
    BYTE argc;
    USHORT uIgnore;         // bit n: argument n is a pointer into memory that differs between runs, do not compare it
    TapeBlobSpec rgBlobs[c_cTapeMaxBlobs];
};

#define TB_NONE         { -1, 0, -1, 0, 0 }
#define TB_IN(a, n)     { a, 'i', -1, 0, n }
#define TB_OUT(a, n)    { a, 'o', -1, 0, n }
#define TB_INV(a, s)    { a, 'i', s, 1, 0 }
#define TB_OUTV(a, s)   { a, 'o', s, 1, 0 }
#define TB1(a)          { a, TB_NONE, TB_NONE }
#define TB2(a, b)       { a, b, TB_NONE }
#define TB3(a, b, c)    { a, b, c }
#define TB0             { TB_NONE, TB_NONE, TB_NONE }
#define IG(n)           (USHORT)(1u << (n))

// Every import that reaches outside the process or can differ between runs. The rest (heap, locks, generic tables,
// EqualRect, IntersectRect, the CRT) are pure and stay real on both sides.
inline const TapeCallSpec g_rgTapeImports[] =
{
    { "dwmcore.dll", "MilCompositionEngine_DeinitializePartitionManager", 0, 0, TB0 },
    { "dwmcore.dll", "MilChannel_BeginCommand", 4, IG(1), TB1(TB_INV(1, 2)) },
    { "dwmcore.dll", "MilChannel_AppendCommandData", 3, IG(1), TB1(TB_INV(1, 2)) },
    { "dwmcore.dll", "MilChannel_EndCommand", 1, 0, TB0 },
    { "dwmcore.dll", "MilResource_DuplicateHandle", 4, IG(3), TB1(TB_OUT(3, 4)) },
    { "dwmcore.dll", "MilTransport_AddRef", 1, 0, TB0 },
    { "dwmcore.dll", "MilConnection_DestroyChannel", 1, 0, TB0 },
    { "dwmcore.dll", "MilCompositionEngine_GetComposedEventId", 1, IG(0), TB1(TB_OUT(0, 4)) },
    { "dwmcore.dll", "MilComposition_PeekNextMessage", 4, IG(1) | IG(3), TB2(TB_OUT(1, 60), TB_OUT(3, 4)) },
    { "dwmcore.dll", "MilComposition_WaitForNextMessage", 6, IG(2) | IG(5), TB1(TB_OUT(5, 4)) },
    { "dwmcore.dll", "MilCompositionEngine_GetFeedbackReader", 1, IG(0), TB1(TB_OUT(0, 8)) },
    { "dwmcore.dll", "MilConnection_CreateChannel", 3, IG(2), TB1(TB_OUT(2, 8)) },
    { "dwmcore.dll", "MilChannel_SetReceiveBroadcastMessages", 2, 0, TB0 },
    { "dwmcore.dll", "MilTransport_DisconnectTransport", 1, 0, TB0 },
    { "dwmcore.dll", "MilTransport_ShutDownConnectionManager", 1, 0, TB0 },
    { "dwmcore.dll", "MilTransport_Release", 1, 0, TB0 },
    { "dwmcore.dll", "MilTransport_Create", 4, IG(1) | IG(3), TB2(TB_INV(1, 2), TB_OUT(3, 8)) },
    { "dwmcore.dll", "MilTransport_InitializeConnectionManager", 2, IG(0) | IG(1), TB1(TB_OUT(1, 8)) },
    { "dwmcore.dll", "MilTransport_CreateSurfaceManager", 1, IG(0), TB1(TB_OUT(0, 8)) },
    { "dwmcore.dll", "MilCompositionEngine_InitializePartitionManager", 3, IG(1), TB0 },
    { "dwmcore.dll", "MilCoreClientIsDwm", 0, 0, TB0 },
    { "dwmcore.dll", "MilVersionCheck", 1, 0, TB0 },
    { "dwmcore.dll", "MilResource_ReleaseOnChannel", 3, IG(2), TB0 },
    { "dwmcore.dll", "MilChannel_SendSyncCommand", 5, IG(0) | IG(3), TB2(TB_INV(0, 1), TB_OUTV(3, 4)) },
    { "dwmcore.dll", "MilComposition_SyncFlush", 1, 0, TB0 },
    { "dwmcore.dll", "MilResource_SendCommand", 3, IG(0), TB1(TB_INV(0, 1)) },
    { "dwmcore.dll", "MilChannel_GetMarshalType", 2, IG(1), TB1(TB_OUT(1, 4)) },
    { "dwmcore.dll", "MilChannel_CommitChannel", 1, 0, TB0 },
    { "dwmcore.dll", "MilResource_CreateOrAddRefOnChannel", 3, IG(2), TB2(TB_IN(2, 4), TB_OUT(2, 4)) },

    { "USER32.dll", "GetWindowCompositionInfo", 2, IG(1), TB1(TB_OUT(1, 32)) },
    { "USER32.dll", "GetWindowCompositionAttribute", 2, IG(1), TB0 },   // its out data is behind a pointer: c_iBlobCompositionData
    { "USER32.dll", "IsWindowInDestroy", 1, 0, TB0 },
    { "USER32.dll", "GhostWindowFromHungWindow", 1, 0, TB0 },
    { "USER32.dll", "GetWindowRgnEx", 3, 0, TB0 },
    { "USER32.dll", "GetGuiResources", 2, IG(0), TB0 },
    { "USER32.dll", "GetWindowRect", 2, IG(1), TB1(TB_OUT(1, 16)) },
    { "USER32.dll", "GetClientRect", 2, IG(1), TB1(TB_OUT(1, 16)) },
    { "USER32.dll", "MapWindowPoints", 4, IG(2), TB2(TB_IN(2, 16), TB_OUT(2, 16)) },
    { "USER32.dll", "GetDC", 1, 0, TB0 },
    { "USER32.dll", "ReleaseDC", 2, 0, TB0 },
    { "USER32.dll", "InvalidateRect", 3, IG(1), TB1(TB_IN(1, 16)) },
    { "USER32.dll", "IsWindow", 1, 0, TB0 },
    { "USER32.dll", "PostMessageW", 4, 0, TB0 },
    { "USER32.dll", "GetSystemMetrics", 1, 0, TB0 },
    { "USER32.dll", "OpenClipboard", 1, 0, TB0 },
    { "USER32.dll", "EmptyClipboard", 0, 0, TB0 },
    { "USER32.dll", "SetClipboardData", 2, 0, TB0 },
    { "USER32.dll", "CloseClipboard", 0, 0, TB0 },
    { "USER32.dll", "#1553", 3, IG(2), TB1(TB_OUT(2, 8)) },             // DwmGetDxRgn

    { "GDI32.dll", "CreateRectRgn", 4, 0, TB0 },
    { "GDI32.dll", "CreateRectRgnIndirect", 1, IG(0), TB1(TB_IN(0, 16)) },
    { "GDI32.dll", "OffsetRgn", 3, 0, TB0 },
    { "GDI32.dll", "CombineRgn", 4, 0, TB0 },
    { "GDI32.dll", "ExtCreateRegion", 3, IG(0) | IG(2), TB0 },
    { "GDI32.dll", "GetRegionData", 3, IG(2), TB1(TB_OUTV(2, 1)) },
    { "GDI32.dll", "GetRgnBox", 2, IG(1), TB1(TB_OUT(1, 16)) },
    { "GDI32.dll", "GetRandomRgn", 3, 0, TB0 },
    { "GDI32.dll", "CreateCompatibleDC", 1, 0, TB0 },
    { "GDI32.dll", "CreateCompatibleBitmap", 3, 0, TB0 },
    { "GDI32.dll", "CreateDIBSection", 6, IG(1) | IG(3), TB1(TB_OUT(3, 8)) },
    { "GDI32.dll", "SelectObject", 2, 0, TB0 },
    { "GDI32.dll", "DeleteObject", 1, 0, TB0 },
    { "GDI32.dll", "DeleteDC", 1, 0, TB0 },
    { "GDI32.dll", "BitBlt", 9, 0, TB0 },
    { "GDI32.dll", "#1001", 3, IG(2), TB0 },                            // DwmHLsurfSetPresentFlags: it takes two, the third is r8 garbage
    { "GDI32.dll", "#1007", 5, IG(2) | IG(3) | IG(4), TB3(TB_OUT(2, 8), TB_OUT(3, 8), TB_OUT(4, 4)) },  // DwmHLSurfGetDirtyRgn

    { "KERNEL32.dll", "GetTickCount", 0, 0, TB0 },
    { "KERNEL32.dll", "GetCurrentProcessId", 0, 0, TB0 },
    { "KERNEL32.dll", "RegGetValueW", 7, IG(0) | IG(1) | IG(2) | IG(4) | IG(5) | IG(6), TB1(TB_OUT(5, 4)) },
    { "ntdll.dll", "NtQueryInformationProcess", 5, IG(0) | IG(2) | IG(4), TB1(TB_OUTV(2, 3)) },
    { "KERNEL32.dll", "WaitForMultipleObjects", 4, IG(1), TB0 },        // before the channel exists

    // Layer 4. A failed check and DisableInstrumentationBreaking; they come last, so that tapes from before them still replay.
    { "API-MS-Win-Core-LocalRegistry-L1-1-0.dll", "RegOpenKeyExW", 5, IG(1) | IG(4), TB1(TB_OUT(4, 8)) },
    { "API-MS-Win-Core-LocalRegistry-L1-1-0.dll", "RegQueryValueExW", 6, IG(1) | IG(3) | IG(4) | IG(5), TB3(TB_OUT(3, 4), TB_OUT(4, 4), TB_OUT(5, 4)) },
    { "API-MS-Win-Core-LocalRegistry-L1-1-0.dll", "RegCloseKey", 1, 0, TB0 },
};

const int c_cTapeImports = sizeof(g_rgTapeImports) / sizeof(g_rgTapeImports[0]);
const int c_iTapeFeedbackReader = 10;       // MilCompositionEngine_GetFeedbackReader
const int c_iTapeCompositionAttribute = 30; // GetWindowCompositionAttribute
const int c_iTapeSyncFlush = 24;            // MilComposition_SyncFlush
const int c_iTapeSendCommand = 25;          // MilResource_SendCommand

// The original's addresses (IDA) the proxy and the replayer need.
const ULONGLONG c_eaTapeBase = 0x7FF71980000;
const ULONGLONG c_eaIDwmWindowVtable = 0x7FF71997710;
const ULONGLONG c_eaManagerVtable = 0x7FF719978C0;

// The exports, in ordinal order.
enum TapeExport
{
    ExpInitializeTransport, ExpDispatchMessage, ExpEnableMMCSS, ExpFailMessage, ExpInitialize, ExpLockMemoryAllocations,
    ExpPlayingVideo, ExpSetClientChannel, ExpSetClientRenderTarget, ExpShouldRemainOnHibernate, ExpShutdown,
    ExpWaitForMultipleObjects, ExpShutdownTransport, ExpVersionCheck, ExpCount
};

inline const char *const g_rgTapeExportNames[ExpCount] =
{
    "DwmInitializeTransport", "DwmRedirectionManagerDispatchMessage", "DwmRedirectionManagerEnableMMCSS",
    "DwmRedirectionManagerFailMessage", "DwmRedirectionManagerInitialize", "DwmRedirectionManagerLockMemoryAllocations",
    "DwmRedirectionManagerPlayingVideo", "DwmRedirectionManagerSetClientChannel",
    "DwmRedirectionManagerSetClientRenderTarget", "DwmRedirectionManagerShouldRemainOnHibernate",
    "DwmRedirectionManagerShutdown", "DwmRedirectionManagerWaitForMultipleObjects", "DwmShutdownTransport", "DwmVersionCheck",
};

// The out-buffers of each IDwmWindow slot: argument index after `this`, and size. iOut < 0: none.
struct TapeGetterSpec { signed char iOut; BYTE cbOut; signed char iOut2; BYTE cbOut2; };
#define TG_     { -1, 0, -1, 0 }
#define TGR     { 0, 16, -1, 0 }    // a RECT or MARGINS as the first argument
#define TGH     { 1, 4, -1, 0 }     // (channel, UINT *handle)
inline const TapeGetterSpec g_rgTapeGetters[c_cIDwmWindowSlots] =
{
    TG_, TG_, TG_, TG_, TG_, TG_, TG_, TG_,     // 0x00-0x38
    TGR, TGR, TGR, TGR,                         // 0x40-0x58
    TG_, TG_, TG_, TG_,                         // 0x60-0x78
    TGR,                                        // 0x80 GetClientGlassMargins
    TG_, TG_, TG_, TG_, TG_, TG_, TG_,          // 0x88-0xB8
    TG_, TG_, TG_, TG_, TG_, TG_,               // 0xC0-0xE8
    TGH, TGH,                                   // 0xF0, 0xF8 client node and clone
    { 0, 8, -1, 0 },                            // 0x100 GetBlurBehindGeometry
    TGH, TGH,                                   // 0x108, 0x110 clip, surface
    { 0, 4, 1, 4 },                             // 0x118 GetSourceModifications
    TG_, TG_, TG_, TG_,                         // 0x120-0x138
};
