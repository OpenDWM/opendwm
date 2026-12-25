// PORT10: the kernel's DirectComposition frame (KernelFrame.h; docs/dcomp-plan.md §5.1, D1).
//
// Everything runs on the composition thread, except the token thread, which only reads what Start set before it began.

#include "platform/KernelFrame.h"

#include <string.h>
#include <winternl.h>
#include <d3dkmthk.h>
#include <dxgi.h>

#include "platform/Adapters.h"
#include "platform/AppMessages.h"
#include "platform/DCompDecoder.h"
#include "platform/DCompDump.h"
#include "platform/DCompStream.h"
#include "platform/DCompTargets.h"
#include "platform/DragRegions.h"
#include "platform/Log.h"
#include "platform/Platform.h"
#include "platform/RemoteDisplay.h"
#include "CWindowNode.h"
#include "RemoteOutput.h"
#include "SharedVisuals.h"
#include "platform/DCompSurfaces.h"
#include "platform/Tokens10240.h"

namespace
{
// The system calls' structures, 10240's and 19041-19045's (docs/win10-19041-plan.md §7 Q2). The bindings are in
// Bindings.inl.

// COMPOSITION_FRAME_INFO, which NtDCompositionBeginFrame copies: 40 bytes on 10240, 48 on 19041 (win32kbase
// 0x1C006FFF0). 10240 dwmcore's CCrossThreadComposition::OnBeginComposition (0x1800219F0) fills it from the scheduler's
// frame record: +0 its last vsync, +8 its frame time (one compose period later), +20 the composition rate (CRateInfo
// +0x24), 60/1 without a scheduler; 19041's CComposition::PreRender (0x180071E90) fills the same. win32kbase keeps +0, +8
// and +20 in the connection for its clients' frame statistics (the genuine DWM's probe log: DCOMPOSITION_FRAME_STATISTICS
// lastFrameTime is +8). 10240 keeps +28/+32 as CConnection::s_minSafeFeatureLevel / s_maxHardwareFeatureLevel; 19041
// keeps +28..+43 as CConnection::s_capabilityInfo (CConnection::BeginFrame 0x1C0070230) and hands them to applications
// (NtDCompositionGetFrameStatistics), which 19041 dwmcore's CDeviceManager::UpdateFeatureLevels (0x1800D2160) fills: +28
// its devices' lowest feature level, +32 their highest (both 0x9100 without a device), +36 whether one of them is a
// software device, +40 whether every device is at least 9_3 and allows effects. One structure serves both builds: 10240
// reads the first 40 bytes, where +36 is 0 as well.
struct FrameInfo
{
    UINT64 qpcVBlank;               // +0
    UINT64 qpcFrameTime;            // +8
    UINT uFrameCount;               // +16 traced by the kernel (10240: a count from the frame record)
    UINT uRateNumerator;            // +20
    UINT uRateDenominator;          // +24
    UINT uMinSafeFeatureLevel;      // +28
    UINT uMaxHardwareFeatureLevel;  // +32
    UINT fSoftwareDevice;           // +36 19041 (10240: reserved)
    UINT fEffectsAllowed;           // +40 19041
    UINT uReserved;                 // +44
};
static_assert(sizeof(FrameInfo) == 48, "COMPOSITION_FRAME_INFO");
// NtDCompositionRetireFrame copies 32 bytes of statistics (win32kbase 0x1C0049C80), which 10240's scheduler fills as a
// DXGI_FRAME_STATISTICS (CPartitionVerticalBlankScheduler::RetireFrame 0x1800531B0).
static_assert(sizeof(DXGI_FRAME_STATISTICS) == 32, "NtDCompositionRetireFrame");

// NtTokenManagerThread's argument: 24 bytes on both builds (10240 win32kbase 0x1C0012650, 19041 dxgkrnl 0x1C000DE60;
// the count must not be 0). The array is the build's: 10240 takes D3DKMT_HANDLEs, 19041 CSM_TOKEN_ADAPTER_INFOs.
struct TokenThreadArgs
{
    HANDLE hStopEvent;              // the call returns when it is set
    const void *pAdapters;
    UINT cAdapters;
};
static_assert(sizeof(TokenThreadArgs) == 24, "NtTokenManagerThread");

// 19041's CSM_TOKEN_ADAPTER_INFO (dxgkrnl CAdapter::Initialize 0x1C00129DC): the kernel opens the adapter from the LUID
// itself, and takes the DWM's render fence only when one is given. 19041's dwmcore makes one per DXGI adapter from its
// LUID alone (CGlobalSurfaceManager::EnsureAdapterInfo 0x180030C00); this DWM has no such fence.
struct TokenAdapterInfo
{
    LUID luid;                      // +0
    HANDLE hRenderFence;            // +8 nullptr: none
    UINT64 uReserved;               // +16
};
static_assert(sizeof(TokenAdapterInfo) == 24, "CSM_TOKEN_ADAPTER_INFO");

bool Is19041()
{
    DWORD build = Platform::GetOsBuild();
    return build >= Platform::c_build19041 && build <= Platform::c_build19045;
}

typedef NTSTATUS(NTAPI *PFN_OpenSectionAndEvents)(HANDLE *phSection, UINT64 *pcbSection, HANDLE *phReady,
                                                  HANDLE *phReady2);
typedef NTSTATUS(NTAPI *PFN_TokenManagerThread)(const TokenThreadArgs *pArgs);
typedef NTSTATUS(NTAPI *PFN_CreateConnection)(HANDLE hEvent, UINT64 *phConnection);
typedef NTSTATUS(NTAPI *PFN_DestroyConnection)(UINT64 hConnection);
typedef NTSTATUS(NTAPI *PFN_GetConnectionBatch)(UINT64 hConnection, const UINT64 *pFrameId, void **ppList);
typedef NTSTATUS(NTAPI *PFN_BeginFrame)(UINT64 hConnection, const FrameInfo *pInfo, UINT64 *pFrameId);
// GetFrameLegacyTokens and GetFrameSurfaceUpdates: the frame, the records copied into the section, whether more remain.
typedef NTSTATUS(NTAPI *PFN_GetFrameRecords)(const UINT64 *pFrameId, UINT *pcRecords, int *pfMore);
// ConfirmFrame and DiscardFrame.
typedef NTSTATUS(NTAPI *PFN_FrameCall)(UINT64 hConnection, const UINT64 *pFrameId);
typedef NTSTATUS(NTAPI *PFN_RetireFrame)(UINT64 hConnection, const UINT64 *pFrameId, const DXGI_FRAME_STATISTICS *pStats);

const UINT c_cbTokenHeader = 16;        // a legacy token: Model, TokenSize, CompositionBindingId (Tokens10240.h)
const UINT c_cMaxCalls = 64;            // GetFrameLegacyTokens / GetFrameSurfaceUpdates calls per frame
const UINT c_cMaxHeaders = 65536;       // a frame's header list
const UINT c_cMaxAdapters = 8;
const UINT c_cMaxLogged = 40;

enum State
{
    StateNotTried,
    StateRunning,
    StateFailed,
};
State s_state;

const DCompStream::Format *s_pStream;  // nullptr: the build's batches are not read (they still go back)
const DCompStream::SurfaceFormat *s_pSurfaces; // nullptr: the build's surface updates are not read
HANDLE s_hSection;
const BYTE *s_pView;
UINT64 s_cbView;
HANDLE s_hReady;                        // the token manager's "tokens ready" event (BeginFrame clears it)
HANDLE s_hReady2;
HANDLE s_hConnectionEvent;              // set by the kernel when batches arrive
UINT64 s_hConnection;
HANDLE s_hStop;
HANDLE s_hThread;
volatile LONG s_fStopThread;
UINT s_rgAdapters[c_cMaxAdapters];
LUID s_rgAdapterLuids[c_cMaxAdapters];
TokenAdapterInfo s_rgAdapterInfos[c_cMaxAdapters];  // 19041's token thread argument, from the LUIDs
UINT s_cAdapters;

// The kernel frames begun and not yet retired or discarded. The scheduler has at most two (a presented one waiting for
// its retirement, the one being composed); 10240's DWM too (the tapes).
const UINT c_cMaxFrames = 4;
const UINT c_cMaxSync = 8;
struct Frame
{
    const void *pKey;                   // the scheduler's frame record
    UINT64 id;                          // 0: a free slot
    bool fConfirmed;
    UINT cSync;
    HANDLE rghSync[c_cMaxSync];         // PARTITION_SYNCHRONIZE events set when the frame is confirmed
};
Frame s_rgFrames[c_cMaxFrames];

struct Counts
{
    UINT64 frames, confirmed, retired, discarded, released;
    UINT64 opened, closed, batches, bytes, items, malformed, dwmBatches, ordered, otherHeaders;
    UINT64 syncNow, syncWithFrame, surfaceUpdates, handlesClosed;
} s_counts;
UINT s_cErrorsLogged;

UINT U32(const BYTE *p)
{
    UINT u;
    memcpy(&u, p, sizeof(u));
    return u;
}

UINT64 U64(const BYTE *p)
{
    UINT64 u;
    memcpy(&u, p, sizeof(u));
    return u;
}

const BYTE *Pointer(const BYTE *p)
{
    const BYTE *pv;
    memcpy(&pv, p, sizeof(pv));
    return pv;
}

void LogError(const wchar_t *pszWhat, NTSTATUS status)
{
    if (s_cErrorsLogged++ < c_cMaxLogged)
        PlatformLog::Write(L"frames: %s failed 0x%08X", pszWhat, (UINT)status);
}

void CloseIf(HANDLE *ph)
{
    if (*ph)
        CloseHandle(*ph);
    *ph = nullptr;
}

// Keeps an adapter's handle for the token thread, or closes it when its adapter is open already.
void AddAdapter(UINT hAdapter, const LUID &luid)
{
    for (UINT i = 0; i < s_cAdapters; ++i)
    {
        if (s_rgAdapterLuids[i].LowPart == luid.LowPart && s_rgAdapterLuids[i].HighPart == luid.HighPart)
        {
            D3DKMT_CLOSEADAPTER close = {hAdapter};
            D3DKMTCloseAdapter(&close);
            return;
        }
    }
    s_rgAdapterLuids[s_cAdapters] = luid;
    s_rgAdapters[s_cAdapters] = hAdapter;
    TokenAdapterInfo info = {luid, nullptr, 0};
    s_rgAdapterInfos[s_cAdapters] = info;
    ++s_cAdapters;
}

// The token thread's adapters, one handle each: the attached displays' adapters, as CMilSurfaceManager::
// InitializePresentHistory opens them, then every other DXGI adapter by its LUID, as 10240's token thread takes every
// adapter of the DXGI enumeration (CSurfaceManager::EnsureAdapterHandles 0x180071810). They stay open while the floor
// runs: the token thread's kernel side holds their present-queue events. A display change reaches them with the next
// engine (Stop, then Start). 19041's token thread takes the adapters' LUIDs and opens them itself; the handles stay
// open all the same.
// BUG FIX: only the displays' adapters were given, so the Basic Render Driver's tokens, which WARP clients present on,
// were never taken. Once Windows' own DWM has taken them in a session, a WARP client's present carries its commit's
// sync key, and the kernel holds the commit until a DWM takes that token (win32kbase CBatch::ShouldDefer 0x1C00A9708,
// CSynchronizationManager::NotifyPresent 0x1C0053E70): under OpenDWM nothing of that client showed again in the
// session (dcompsuite's factory.warp after a run under Windows' DWM, 2026-12-05).
void OpenAdapters()
{
    DISPLAY_DEVICEW device = {};
    device.cb = sizeof(device);
    for (DWORD iDevice = 0; s_cAdapters < c_cMaxAdapters && EnumDisplayDevicesW(nullptr, iDevice, &device, 0); ++iDevice)
    {
        if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) && !(device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER))
        {
            // The session's remote display has no adapter behind its DC, and an indirect display's renders nothing: the
            // one that renders them (RemoteOutput.h).
            bool fRemote = Platform::IsRemoteDisplayDriver(device.DeviceString);
            HDC hdc = fRemote ? nullptr : CreateDCW(nullptr, device.DeviceName, nullptr, nullptr);
            if (hdc || fRemote)
            {
                D3DKMT_OPENADAPTERFROMHDC open = {};
                NTSTATUS status = RemoteOutput::OpenRenderAdapter(device.DeviceName, hdc, &open.hAdapter, &open.AdapterLuid);
                if (hdc)
                    DeleteDC(hdc);
                if (fRemote)
                    PlatformLog::Write(L"frames: remote display %s: its adapter 0x%08X:%08X, open 0x%08X",
                                       device.DeviceName, (UINT)open.AdapterLuid.HighPart, (UINT)open.AdapterLuid.LowPart,
                                       (UINT)status);
                if (status >= 0)
                    AddAdapter(open.hAdapter, open.AdapterLuid);
            }
        }
        memset(&device, 0, sizeof(device));
        device.cb = sizeof(device);
    }

    IDXGIFactory *pFactory = nullptr;
    if (FAILED(CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void **>(&pFactory))))
        return;
    IDXGIAdapter *pAdapter = nullptr;
    for (UINT i = 0; s_cAdapters < c_cMaxAdapters && SUCCEEDED(pFactory->EnumAdapters(i, &pAdapter)); ++i)
    {
        DXGI_ADAPTER_DESC desc;
        UINT hAdapter = 0;
        if (SUCCEEDED(pAdapter->GetDesc(&desc)) && Platform::OpenAdapterByLuid(desc.AdapterLuid, &hAdapter))
            AddAdapter(hAdapter, desc.AdapterLuid);
        pAdapter->Release();
    }
    pFactory->Release();
}

// The DWM's token thread (10240 dwmcore CSurfaceManager::ProcessKernelTokens, 19041's CGlobalSurfaceManager::
// ProcessKernelTokens 0x180030A70): it lives in the kernel, and comes back only when the stop event is set or the call
// fails.
DWORD WINAPI TokenThread(void *)
{
    PFN_TokenManagerThread pfn = PLATFORM_CALL(TokenManagerThread, PFN_TokenManagerThread);
    const void *pAdapters = Is19041() ? static_cast<const void *>(s_rgAdapterInfos) : s_rgAdapters;
    for (UINT cRuns = 0; pfn && !s_fStopThread; ++cRuns)
    {
        TokenThreadArgs args = {s_hStop, pAdapters, s_cAdapters};
        NTSTATUS status = pfn(&args);
        if (cRuns < c_cMaxLogged)
            PlatformLog::Write(L"frames: token thread returned 0x%08X", (UINT)status);
        if (!s_fStopThread)
            Sleep(status < 0 ? 1000 : 50);
    }
    return 0;
}

// ---- Frames ---------------------------------------------------------------------------------------------------------

Frame *Find(const void *pKey)
{
    for (Frame &frame : s_rgFrames)
    {
        if (frame.id && frame.pKey == pKey)
            return &frame;
    }
    return nullptr;
}

// A free slot, else the oldest frame's, ended.
void DiscardFrame(Frame *pFrame);
Frame *TakeSlot()
{
    Frame *pOldest = nullptr;
    for (Frame &frame : s_rgFrames)
    {
        if (!frame.id)
            return &frame;
        if (!pOldest || frame.id < pOldest->id)
            pOldest = &frame;
    }
    DiscardFrame(pOldest);
    return pOldest;
}

void SetSyncEvent(HANDLE hEvent)
{
    SetEvent(hEvent);
    CloseHandle(hEvent);
}

// The frame's slot is free again; the events that waited for it are set.
void Release(Frame *pFrame)
{
    for (UINT i = 0; i < pFrame->cSync; ++i)
        SetSyncEvent(*(pFrame->rghSync + i));
    memset(pFrame, 0, sizeof(*pFrame));
}

void ConfirmFrame(Frame *pFrame)
{
    if (!pFrame->fConfirmed)
    {
        NTSTATUS status = PLATFORM_CALL(DCompositionConfirmFrame, PFN_FrameCall)(s_hConnection, &pFrame->id);
        if (status < 0)
            LogError(L"ConfirmFrame", status);
        else
            ++s_counts.confirmed;
        pFrame->fConfirmed = true;
    }
    for (UINT i = 0; i < pFrame->cSync; ++i)
        SetSyncEvent(*(pFrame->rghSync + i));
    pFrame->cSync = 0;
}

void DiscardFrame(Frame *pFrame)
{
    ConfirmFrame(pFrame);
    NTSTATUS status = PLATFORM_CALL(DCompositionDiscardFrame, PFN_FrameCall)(s_hConnection, &pFrame->id);
    if (status < 0)
        LogError(L"DiscardFrame", status);
    else
        ++s_counts.discarded;
    Release(pFrame);
}

// PARTITION_SYNCHRONIZE (Qd8): the event is ours (the kernel opened it in this process). Its client waits up to 2 s.
void Synchronize(HANDLE hEvent, UINT fWithFrame, Frame *pFrame)
{
    if (fWithFrame && pFrame->cSync < c_cMaxSync)
    {
        *(pFrame->rghSync + pFrame->cSync) = hEvent;
        ++pFrame->cSync;
        ++s_counts.syncWithFrame;
    }
    else
    {
        SetSyncEvent(hEvent);
        ++s_counts.syncNow;
    }
}

// An application channel's batch: its items are walked, PARTITION_SYNCHRONIZE answered, the rest decoded into the
// composition (DCompDecoder.h) when there is one, and the handles of this process that the commands carry are closed:
// the decoder keeps none. (A shared section's view, which dwmcore maps while the command runs, keeps its section.)
void ReadBatch(const BYTE *pData, UINT cb, UINT channel, Frame *pFrame, CComposition *pComposition)
{
    const DCompStream::Format &format = *s_pStream;
    ++s_counts.batches;
    s_counts.bytes += cb;
    for (UINT ib = 0; pData && ib < cb;)
    {
        UINT cbItem = cb - ib >= 8 ? U32(pData + ib) : 0;
        if (cbItem < 8 || (cbItem & 3) || cbItem > cb - ib)
        {
            ++s_counts.malformed;
            break;
        }
        const BYTE *pItem = pData + ib;
        UINT opcode = U32(pItem + 4);
        if (opcode == format.opSynchronize && cbItem == format.cbSynchronize)
        {
            HANDLE hEvent;
            memcpy(&hEvent, pItem + format.ibSyncEvent, sizeof(hEvent));
            Synchronize(hEvent, U32(pItem + format.ibSyncFlag), pFrame);
        }
        else if (pComposition)
        {
            DCompDecoder::Decode(pComposition, format, channel, pItem + 4, cbItem - 4);
        }
        for (const DCompStream::OwnedHandle &owned : format.rgOwned)
        {
            if (owned.opcode && opcode == owned.opcode && cbItem == owned.cbItem)
            {
                HANDLE h;
                memcpy(&h, pItem + owned.ibHandle, sizeof(h));
                if (h)
                {
                    CloseHandle(h);
                    ++s_counts.handlesClosed;
                }
            }
        }
        ++s_counts.items;
        ib += cbItem;
    }
}

// NtDCompositionGetConnectionBatch's header list. Its memory stays mapped until ConfirmFrame.
void ReadList(const BYTE *pHeader, Frame *pFrame, CComposition *pComposition, KernelFrame::OrderedBatches pfnOrdered)
{
    if (!s_pStream)
        return;
    const DCompStream::Format &format = *s_pStream;
    for (UINT i = 0; pHeader && i < c_cMaxHeaders; ++i, pHeader = Pointer(pHeader + format.ibNext))
    {
        UINT type = U32(pHeader + format.ibType);
        UINT channel = U32(pHeader + format.ibChannel);
        if (type == format.typeOpened)
        {
            ++s_counts.opened;
            if (pComposition)
                DCompDecoder::OpenChannel(pComposition, channel);
        }
        else if (type == format.typeClosed)
        {
            ++s_counts.closed;
            if (pComposition)
                DCompDecoder::CloseChannel(pComposition, channel);
        }
        else if (type == format.typeApplication)
            ReadBatch(Pointer(pHeader + format.ibData), U32(pHeader + format.ibcbData), channel, pFrame, pComposition);
        else if (type == format.typeDwm)
        {
            // Our DWM channel's: the value submitted with it is the header's data field (10240 dwmcore
            // CComposition::ProcessPartitionCommand 0x18004FFA0 takes it as its batch object): 0 for a target's
            // reference (DCompTargets.h), an ordered batch's sequence number (SubmitOrder).
            ++s_counts.dwmBatches;
            UINT64 sequence = U64(pHeader + format.ibData);
            if (sequence && pComposition && pfnOrdered)
            {
                ++s_counts.ordered;
                pfnOrdered(pComposition, sequence);
            }
        }
        else
            ++s_counts.otherHeaders;
    }
}

// The frame's legacy tokens, each to the token adapter, a section's worth per call.
void TakeLegacyTokens(UINT64 id)
{
    PFN_GetFrameRecords pfn = PLATFORM_CALL(DCompositionGetFrameLegacyTokens, PFN_GetFrameRecords);
    for (UINT iCall = 0; iCall < c_cMaxCalls; ++iCall)
    {
        UINT cTokens = 0;
        int fMore = 0;
        NTSTATUS status = pfn(&id, &cTokens, &fMore);
        if (status < 0)
        {
            LogError(L"GetFrameLegacyTokens", status);
            return;
        }
        const BYTE *p = s_pView;
        const BYTE *pEnd = s_pView + s_cbView;
        for (UINT i = 0; i < cTokens && pEnd - p >= (ptrdiff_t)c_cbTokenHeader; ++i)
        {
            UINT cb = U32(p + 4);
            if (cb < c_cbTokenHeader || (ptrdiff_t)cb > pEnd - p)
            {
                LogError(L"token size", (NTSTATUS)cb);
                break;
            }
            Tokens10240::TakeToken(p, cb);
            p += cb;
        }
        if (!fMore)
            return;
    }
}

// The frame's composition surface updates (CSM_SURFACE_UPDATEs in the section, after the legacy tokens were read from
// it), each call's to DCompSurfaces (which deletes their dirty regions and releases their fences in this frame), as
// 10240's dwmcore does. (guess) The surfaces' buffers go back to their clients when the frame is retired or discarded.
void TakeSurfaceUpdates(UINT64 id, CComposition *pComposition)
{
    PFN_GetFrameRecords pfn = PLATFORM_CALL(DCompositionGetFrameSurfaceUpdates, PFN_GetFrameRecords);
    for (UINT iCall = 0; iCall < c_cMaxCalls; ++iCall)
    {
        UINT cUpdates = 0;
        int fMore = 0;
        NTSTATUS status = pfn(&id, &cUpdates, &fMore);
        if (status < 0)
        {
            LogError(L"GetFrameSurfaceUpdates", status);
            return;
        }
        s_counts.surfaceUpdates += cUpdates;
        if (s_pSurfaces && s_pView)
        {
            UINT cbUpdate = s_pSurfaces->cbUpdate;
            UINT cFit = cbUpdate ? (UINT)(s_cbView / cbUpdate) : 0;
            DCompSurfaces::ProcessUpdates(pComposition, *s_pSurfaces, s_pView, cUpdates < cFit ? cUpdates : cFit, id);
        }
        if (!fMore)
            return;
    }
}

void LogProgress()
{
    UINT64 c = s_counts.frames;
    if ((c & (c - 1)) != 0 && c % 1000 != 0)
        return;
    PlatformLog::Write(L"frames: %llu begun, %llu confirmed, %llu retired, %llu discarded, %llu released; "
                       L"%llu surface updates",
                       c, s_counts.confirmed, s_counts.retired, s_counts.discarded, s_counts.released,
                       s_counts.surfaceUpdates);
    PlatformLog::Write(L"frames: channels %llu opened, %llu closed; %llu batches (%llu bytes, %llu items, %llu "
                       L"malformed), %llu DWM (%llu ordered), %llu other; sync %llu at once, %llu with the frame; %llu "
                       L"handles closed",
                       s_counts.opened, s_counts.closed, s_counts.batches, s_counts.bytes, s_counts.items,
                       s_counts.malformed, s_counts.dwmBatches, s_counts.ordered, s_counts.otherHeaders, s_counts.syncNow,
                       s_counts.syncWithFrame, s_counts.handlesClosed);
    DCompDecoder::LogCounts();
    DCompSurfaces::LogCounts();
    Tokens10240::LogCounts();
    AppMessages::LogCounts();
}
}

bool KernelFrame::Start()
{
    if (s_state != StateNotTried)
        return s_state == StateRunning;
    s_state = StateFailed;

    PFN_OpenSectionAndEvents pfnOpen = PLATFORM_CALL(TokenManagerOpenSectionAndEvents, PFN_OpenSectionAndEvents);
    PFN_CreateConnection pfnConnect = PLATFORM_CALL(DCompositionCreateConnection, PFN_CreateConnection);
    if (!pfnOpen || !pfnConnect || !PLATFORM_CALL(TokenManagerThread, PFN_TokenManagerThread) ||
        !PLATFORM_CALL(DCompositionGetConnectionBatch, PFN_GetConnectionBatch) ||
        !PLATFORM_CALL(DCompositionBeginFrame, PFN_BeginFrame) ||
        !PLATFORM_CALL(DCompositionGetFrameSurfaceUpdates, PFN_GetFrameRecords) ||
        !PLATFORM_CALL(DCompositionGetFrameLegacyTokens, PFN_GetFrameRecords) ||
        !PLATFORM_CALL(DCompositionConfirmFrame, PFN_FrameCall) ||
        !PLATFORM_CALL(DCompositionRetireFrame, PFN_RetireFrame) ||
        !PLATFORM_CALL(DCompositionDiscardFrame, PFN_FrameCall))
    {
        PlatformLog::Write(L"frames: off (no dcomp bindings: build %u)", Platform::GetOsBuild());
        return false;
    }
    // PORT10: the builds whose frame structures this file builds (10240's, 19041-19045's); another build binding the same
    // calls would get structures it may not read so.
    if (Platform::GetOsBuild() != Platform::c_build10240 && !Is19041())
    {
        PlatformLog::Write(L"frames: off (build %u: its frame structures are not known)", Platform::GetOsBuild());
        return false;
    }

    NTSTATUS status = pfnOpen(&s_hSection, &s_cbView, &s_hReady, &s_hReady2);
    if (status < 0)
    {
        // Not the registered DWM (hosted mode): the calls do what they did before.
        PlatformLog::Write(L"frames: off (NtTokenManagerOpenSectionAndEvents 0x%08X)", (UINT)status);
        return false;
    }
    if (s_cbView && s_cbView <= 0x100000)
        s_pView = static_cast<const BYTE *>(MapViewOfFile(s_hSection, FILE_MAP_READ, 0, 0, (SIZE_T)s_cbView));
    s_hConnectionEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    s_hStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (s_pView && s_hConnectionEvent && s_hStop)
    {
        status = pfnConnect(s_hConnectionEvent, &s_hConnection);
        if (status >= 0)
        {
            OpenAdapters();
            if (s_cAdapters)
            {
                s_fStopThread = 0;
                s_hThread = CreateThread(nullptr, 0, TokenThread, nullptr, 0, nullptr);
                if (s_hThread)
                {
                    s_pStream = DCompStream::ForBuild(Platform::GetOsBuild());
                    s_pSurfaces = DCompStream::SurfacesForBuild(Platform::GetOsBuild());
                    s_state = StateRunning;
                    PlatformLog::Write(L"frames: running (section %llu bytes, connection 0x%llX, %u adapters, stream "
                                       L"format %s, surfaces %s)",
                                       s_cbView, s_hConnection, s_cAdapters, s_pStream ? L"known" : L"unknown",
                                       s_pSurfaces ? L"known" : L"unknown");
                    return true;
                }
            }
        }
    }
    PlatformLog::Write(L"frames: off (view %p, connection 0x%08X, %u adapters, error %lu)", s_pView, (UINT)status,
                       s_cAdapters, GetLastError());
    if (s_pView)
        UnmapViewOfFile(s_pView);
    s_pView = nullptr;
    CloseIf(&s_hSection);
    CloseIf(&s_hReady);
    CloseIf(&s_hReady2);
    CloseIf(&s_hConnectionEvent);
    CloseIf(&s_hStop);
    return false;
}

void KernelFrame::Begin(const void *pKey, const Timing &timing, CComposition *pComposition, OrderedBatches pfnOrdered)
{
    if (!Start())
        return;
    if (pKey)
    {
        if (Frame *pOld = Find(pKey))
            DiscardFrame(pOld);     // the scheduler reused its record without retiring or discarding the frame
    }
    Frame *pFrame = TakeSlot();

    FrameInfo info = {};
    info.qpcVBlank = timing.qpcVBlank;
    info.qpcFrameTime = timing.qpcFrameTime;
    info.uFrameCount = (UINT)s_counts.frames;
    info.uRateNumerator = timing.rateNumerator && timing.rateDenominator ? timing.rateNumerator : 60;
    info.uRateDenominator = timing.rateNumerator && timing.rateDenominator ? timing.rateDenominator : 1;
    info.uMinSafeFeatureLevel = 0x9100;         // D3D_FEATURE_LEVEL_9_1
    info.uMaxHardwareFeatureLevel = 0xA100;     // D3D_FEATURE_LEVEL_10_1: this dwmcore's device
    info.fEffectsAllowed = 1;                   // 19041: a 10.1 device
    UINT64 id = 0;
    NTSTATUS status = PLATFORM_CALL(DCompositionBeginFrame, PFN_BeginFrame)(s_hConnection, &info, &id);
    if (status < 0 || !id)
    {
        LogError(L"BeginFrame", status);
        return;
    }
    pFrame->pKey = pKey;
    pFrame->id = id;
    ++s_counts.frames;

    DCompDump::Poll();                              // D2g's diagnostic, on demand: before the batches, which it traces
    // Retrieving the batches also returns the connection to idle, without which the next BeginFrame fails with
    // 0xC0000408 (docs/win10-plan.md §6, Phase 4 part 2).
    void *pList = nullptr;
    status = PLATFORM_CALL(DCompositionGetConnectionBatch, PFN_GetConnectionBatch)(s_hConnection, &id, &pList);
    if (status < 0)
        LogError(L"GetConnectionBatch", status);
    else
        ReadList(static_cast<const BYTE *>(pList), pFrame, pComposition, pfnOrdered);
    CWindowNode::ResolvePendingDCompTargets();      // D2f: targets whose visual this frame's commands made
    SharedVisuals::ResolvePending();                // D5a: the DWM's visuals in applications' trees, the same
    TakeLegacyTokens(id);
    TakeSurfaceUpdates(id, pComposition);
    DCompSurfaces::RecoverLostBuffers(pComposition);   // buffers a lost device took (DCompSurfaces.h)
    DCompSurfaces::AdvanceBufferDevices();              // the devices no render target advances (a WARP client's)
    if (!pKey)
        DiscardFrame(pFrame);
    LogProgress();
}

bool KernelFrame::SubmitOrder(UINT64 sequence)
{
    return s_state == StateRunning && sequence && DCompTargets::SubmitOrder(sequence);
}

void KernelFrame::Confirm(const void *pKey)
{
    if (s_state != StateRunning || !pKey)
        return;
    if (Frame *pFrame = Find(pKey))
        ConfirmFrame(pFrame);
}

void KernelFrame::Retire(const void *pKey, const DXGI_FRAME_STATISTICS &stats)
{
    if (s_state != StateRunning || !pKey)
        return;
    Frame *pFrame = Find(pKey);
    if (!pFrame)
        return;
    ConfirmFrame(pFrame);
    UINT64 id = pFrame->id;
    NTSTATUS status = PLATFORM_CALL(DCompositionRetireFrame, PFN_RetireFrame)(s_hConnection, &id, &stats);
    if (status < 0)
    {
        LogError(L"RetireFrame", status);
        DiscardFrame(pFrame);
        return;
    }
    ++s_counts.retired;
    Release(pFrame);
    // NtDCompositionRetireFrame (win32kbase 0x1C0049C80) also released every older frame of the connection.
    for (Frame &frame : s_rgFrames)
    {
        if (frame.id && frame.id < id)
        {
            ++s_counts.released;
            Release(&frame);
        }
    }
}

void KernelFrame::Discard(const void *pKey)
{
    if (s_state != StateRunning || !pKey)
        return;
    if (Frame *pFrame = Find(pKey))
        DiscardFrame(pFrame);
}

HANDLE KernelFrame::TokensReadyEvent()
{
    return Start() ? s_hReady : nullptr;
}

HANDLE KernelFrame::ConnectionEvent()
{
    return Start() ? s_hConnectionEvent : nullptr;
}

namespace
{
// Everything Start opened, in reverse: the token thread, the frames, the decoder's channels (they were the
// connection's), the connection (10240 dwmcore's CKernelTransport destructor 0x1800E1548 calls
// NtDCompositionDestroyConnection), the section, the events and the adapters.
void Teardown()
{
    if (s_hThread)
    {
        InterlockedExchange(&s_fStopThread, 1);
        SetEvent(s_hStop);
        WaitForSingleObject(s_hThread, 5000);
        CloseHandle(s_hThread);
        s_hThread = nullptr;
    }
    for (Frame &frame : s_rgFrames)
        Release(&frame);
    DragRegions::Reset();
    DCompDecoder::Reset();
    if (s_hConnection)
    {
        if (PFN_DestroyConnection pfn = PLATFORM_CALL(DCompositionDestroyConnection, PFN_DestroyConnection))
        {
            NTSTATUS status = pfn(s_hConnection);
            if (status < 0)
                LogError(L"DestroyConnection", status);
        }
    }
    if (s_pView)
        UnmapViewOfFile(s_pView);
    s_pView = nullptr;
    CloseIf(&s_hSection);
    CloseIf(&s_hReady);
    CloseIf(&s_hReady2);
    CloseIf(&s_hConnectionEvent);
    CloseIf(&s_hStop);
    for (UINT i = 0; i < s_cAdapters; ++i)
    {
        D3DKMT_CLOSEADAPTER close = {};
        close.hAdapter = *(s_rgAdapters + i);
        D3DKMTCloseAdapter(&close);
    }
    s_cAdapters = 0;
    s_hConnection = 0;
    s_cbView = 0;
    s_pStream = nullptr;
    s_pSurfaces = nullptr;
}
}

void KernelFrame::Stop()
{
    if (s_state != StateRunning)
        return;
    Teardown();
    s_state = StateNotTried;
    PlatformLog::Write(L"frames: stopped (%llu begun so far)", s_counts.frames);
}

void KernelFrame::ResetForTests()
{
    Teardown();
    memset(&s_counts, 0, sizeof(s_counts));
    s_cErrorsLogged = 0;
    s_state = StateNotTried;
}
