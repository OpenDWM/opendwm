// PORT10: the import shim (docs/win10-plan.md, Phase 2). It defines the symbols of the
// original's imports that 10240 lacks or gives another meaning (src/PrivateImports.h), so the classes call them
// unchanged and the linker takes them from here instead of from src/import's libraries.
//
// On Windows 7 each one calls the original's function, bound at runtime (Bindings.inl). On 10240 the DX-client path
// (flip-model swap chains of D3D clients, Windows 7's SfmDx* redirection) is off: no swap chain opens ("not
// redirected"), so none is ever bound, released or confirmed, and the calls that only report (the desktop's frame
// confirmation, the pending bindings, the notification tokens) succeed with nothing to report. Listed in
// docs/win10-plan.md section 6.

#include "PrivateImports.h"
#include "platform/Platform.h"
#include "platform/Tokens10240.h"

#include <winternl.h>
#include <d3dkmthk.h>

namespace
{
typedef BOOL(WINAPI *PFN_SfmDxSetSwapChainStats)(const UINT64 *, const SFMDX_SWAPCHAIN_STATS *);
typedef BOOL(WINAPI *PFN_SfmDxOpenSwapChain)(const UINT64 *, UINT *, SFMDX_SWAPCHAIN_DATA *, UINT64 *);
typedef BOOL(WINAPI *PFN_SfmDxReleaseSwapChain)(const UINT64 *, BOOL);
typedef BOOL(WINAPI *PFN_SfmDxSetSwapChainBindingStatus)(const UINT64 *, BOOL);
typedef BOOL(WINAPI *PFN_SfmDxQuerySwapChainBindingStatus)(const UINT64 *, BOOL *, ULONG *);
typedef void(WINAPI *PFN_SfmDxReportPendingBindingsToDwm)();
typedef BOOL(WINAPI *PFN_DwmGetNotificationTokens)(UINT, UINT *, BYTE *);
typedef BOOL(WINAPI *PFN_DwmHLSurfGetDirtyRgn)(UINT64, UINT64, HRGN *, HRGN *, UINT64 *);
typedef NTSTATUS(APIENTRY *PFN_D3DKMTGetPresentHistory)(D3DKMT_GETPRESENTHISTORY *);
typedef NTSTATUS(APIENTRY *PFN_D3DKMTGetPresentQueueEvent)(D3DKMT_HANDLE, HANDLE *);
const NTSTATUS c_statusProcedureNotFound = (NTSTATUS)0xC000007A;
typedef BOOL(WINAPI *PFN_DwmHLSurfGetDirtyRgnWin10)(UINT64, UINT64, HRGN *, HRGN *, HRGN *, HRGN *, POINTL *, int *,
                                                    int *);

BOOL MissingBool()
{
    Platform::SetMissingError();
    return FALSE;
}

// 10240: a swap chain call on the path that is off.
BOOL NotRedirected()
{
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}
}

extern "C" {

// 10240: the desktop's own confirmation (handle 0, CPartitionVerticalBlankScheduler::ConfirmTokens) has nothing to
// report and succeeds; a swap chain's cannot happen, since none opens.
BOOL WINAPI SfmDxSetSwapChainStats(const UINT64 *phSwapChain, const SFMDX_SWAPCHAIN_STATS *pStats)
{
    if (Platform::IsWin7())
    {
        PFN_SfmDxSetSwapChainStats pfn = PLATFORM_CALL(SfmDxSetSwapChainStats, PFN_SfmDxSetSwapChainStats);
        return pfn ? pfn(phSwapChain, pStats) : MissingBool();
    }
    return *phSwapChain == 0 ? TRUE : NotRedirected();
}

// 10240: FALSE, ERROR_NOT_SUPPORTED. CSurfaceManager then treats the swap chain as not redirected.
BOOL WINAPI SfmDxOpenSwapChain(const UINT64 *phSwapChain, UINT *pcMaxBuffers, SFMDX_SWAPCHAIN_DATA *pData, UINT64 *pAccess)
{
    if (Platform::IsWin7())
    {
        PFN_SfmDxOpenSwapChain pfn = PLATFORM_CALL(SfmDxOpenSwapChain, PFN_SfmDxOpenSwapChain);
        return pfn ? pfn(phSwapChain, pcMaxBuffers, pData, pAccess) : MissingBool();
    }
    return NotRedirected();
}

BOOL WINAPI SfmDxReleaseSwapChain(const UINT64 *phSwapChain, BOOL fNotifyDwm)
{
    if (Platform::IsWin7())
    {
        PFN_SfmDxReleaseSwapChain pfn = PLATFORM_CALL(SfmDxReleaseSwapChain, PFN_SfmDxReleaseSwapChain);
        return pfn ? pfn(phSwapChain, fNotifyDwm) : MissingBool();
    }
    return NotRedirected();
}

BOOL WINAPI SfmDxSetSwapChainBindingStatus(const UINT64 *phSwapChain, BOOL fBound)
{
    if (Platform::IsWin7())
    {
        PFN_SfmDxSetSwapChainBindingStatus pfn =
            PLATFORM_CALL(SfmDxSetSwapChainBindingStatus, PFN_SfmDxSetSwapChainBindingStatus);
        return pfn ? pfn(phSwapChain, fBound) : MissingBool();
    }
    return NotRedirected();
}

BOOL WINAPI SfmDxQuerySwapChainBindingStatus(const UINT64 *phSwapChain, BOOL *pfBound, ULONG *pcPending)
{
    if (Platform::IsWin7())
    {
        PFN_SfmDxQuerySwapChainBindingStatus pfn =
            PLATFORM_CALL(SfmDxQuerySwapChainBindingStatus, PFN_SfmDxQuerySwapChainBindingStatus);
        return pfn ? pfn(phSwapChain, pfBound, pcPending) : MissingBool();
    }
    return NotRedirected();
}

// 10240: nothing is pending.
void WINAPI SfmDxReportPendingBindingsToDwm()
{
    if (Platform::IsWin7())
    {
        PFN_SfmDxReportPendingBindingsToDwm pfn =
            PLATFORM_CALL(SfmDxReportPendingBindingsToDwm, PFN_SfmDxReportPendingBindingsToDwm);
        if (pfn)
            pfn();
    }
}

// gdi32 #1011 (Windows 7); 10240: the token adapter's GDI notification tokens (Tokens10240.h), or, when it does not
// run (hosted mode), TRUE with no tokens (CMilSurfaceManager::GetPresentHistory then reads the present history alone).
BOOL WINAPI DwmGetNotificationTokens(UINT cbBuffer, UINT *pcTokens, BYTE *pBuffer)
{
    if (Platform::IsWin7())
    {
        PFN_DwmGetNotificationTokens pfn = PLATFORM_CALL(DwmGetNotificationTokens, PFN_DwmGetNotificationTokens);
        return pfn ? pfn(cbBuffer, pcTokens, pBuffer) : MissingBool();
    }
    BOOL fResult = TRUE;
    if (Tokens10240::GetNotificationTokens(cbBuffer, pcTokens, pBuffer, &fResult))
        return fResult;
    *pcTokens = 0;
    return TRUE;
}

// gdi32 D3DKMTGetPresentHistory: on 10240 the token adapter's REDIRECTED_GDI tokens, never the adapter's queue, which
// 10240's token thread drains (Tokens10240.h). Without the adapter, the original call.
NTSTATUS APIENTRY D3DKMTGetPresentHistory(D3DKMT_GETPRESENTHISTORY *pHistory)
{
    LONG status = 0;
    if (!Platform::IsWin7() && Tokens10240::GetPresentHistory(pHistory, &status))
        return status;
    PFN_D3DKMTGetPresentHistory pfn = PLATFORM_CALL(D3DKMTGetPresentHistory, PFN_D3DKMTGetPresentHistory);
    return pfn ? pfn(pHistory) : c_statusProcedureNotFound;
}

// gdi32 D3DKMTGetPresentQueueEvent: on 10240 a new handle to the token manager's "tokens ready" event, which wakes the
// partition manager as the adapter's present-queue event did on Windows 7 (Tokens10240.h). Without the adapter, the
// original call (in hosted mode it is refused, 0xC0000022, and dwmcore goes on without present history).
NTSTATUS APIENTRY D3DKMTGetPresentQueueEvent(D3DKMT_HANDLE hAdapter, HANDLE *phEvent)
{
    if (!Platform::IsWin7() && Tokens10240::GetPresentQueueEvent(phEvent))
        return 0;
    PFN_D3DKMTGetPresentQueueEvent pfn = PLATFORM_CALL(D3DKMTGetPresentQueueEvent, PFN_D3DKMTGetPresentQueueEvent);
    return pfn ? pfn(hAdapter, phEvent) : c_statusProcedureNotFound;
}

// gdi32 #1007 DwmHLSurfGetDirtyRgn. Windows 7 (gdi32 0x7FF7FD71350): (surface, id, &dirty, &visible, &flag), info
// class 4 with a 32-byte record; the flag is the surface's flag bit 6 (win32k GrepSfmGetDirtyRgn), written as 4 bytes.
// 10240 (gdi32 0x180042A70): (surface, id, &dirty, &visible, &move, &moveVisible, &moveOffset, &flag, &moveState),
// class 4 (or 9 when the move regions are asked for) with a 56-byte record; the dirty and visible regions keep their
// places, the same flag comes back eighth (win32kfull GrepSfmGetDirtyRgn 0x1C003ED60), and the move data is new. Both
// write the outputs whether or not the call succeeded. Without the move regions 10240 does what Windows 7 did.
// 19041-19045 take 10240's nine (gdi32 forwards them to gdi32full), on the same binding. On a build whose #1007 was
// not audited neither binding resolves, and the call fails like a missing import.
BOOL WINAPI DwmHLSurfGetDirtyRgn(UINT64 hSurface, UINT64 id, HRGN *phrgnDirty, HRGN *phrgnVisible, UINT64 *pResult)
{
    if (Platform::IsWin7())
    {
        PFN_DwmHLSurfGetDirtyRgn pfn = PLATFORM_CALL(DwmHLSurfGetDirtyRgn, PFN_DwmHLSurfGetDirtyRgn);
        return pfn ? pfn(hSurface, id, phrgnDirty, phrgnVisible, pResult) : MissingBool();
    }
    PFN_DwmHLSurfGetDirtyRgnWin10 pfn = PLATFORM_CALL(DwmHLSurfGetDirtyRgnWin10, PFN_DwmHLSurfGetDirtyRgnWin10);
    if (!pfn)
        return MissingBool();
    int fFlag = 0;
    BOOL fResult = pfn(hSurface, id, phrgnDirty, phrgnVisible, nullptr, nullptr, nullptr, &fFlag, nullptr);
    if (pResult)
        *reinterpret_cast<UINT *>(pResult) = (UINT)fFlag;
    return fResult;
}
}
