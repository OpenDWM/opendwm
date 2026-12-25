// PORT10: DirectComposition hwnd targets, the kernel's side (DCompTargets.h; docs/dcomp-plan.md D2f).

#include "platform/DCompTargets.h"

#include "platform/DCompStream.h"
#include "platform/Log.h"
#include "platform/Platform.h"

namespace
{
typedef LONG(NTAPI *PFN_CreateDwmChannel)(UINT *pChannel);
typedef LONG(NTAPI *PFN_ReferenceOnDwmChannel)(UINT dwmChannel, HANDLE hResource, UINT type, UINT *pChannel,
                                               UINT *pHandle);
// 10240 dcomp #1006 (win32kbase NtDCompositionSubmitDWMBatch 0x1C0026320): 2 args.
// 19041 win32u NtDCompositionSubmitDWMBatch (0x1C0074DE0): 3 args (sync object handle, nullptr here).
typedef LONG(NTAPI *PFN_SubmitDwmBatch)(UINT dwmChannel, UINT64 batch);
typedef LONG(NTAPI *PFN_SubmitDwmBatch19041)(UINT dwmChannel, UINT64 batch, HANDLE hSyncObject);

const UINT c_cMaxLogged = 20;

UINT s_dwmChannel;
UINT s_cLogged;
SRWLOCK s_lock = SRWLOCK_INIT;      // the channel's creation: the composition thread references, any thread orders

const LONG c_statusNotImplemented = (LONG)0xC0000002L;

LONG SubmitBatch(UINT dwmChannel, UINT64 batch, bool fHasSync)
{
    if (fHasSync)
    {
        PFN_SubmitDwmBatch19041 pfn = PLATFORM_CALL(DCompositionSubmitDWMBatch, PFN_SubmitDwmBatch19041);
        return pfn ? pfn(dwmChannel, batch, nullptr) : c_statusNotImplemented;
    }
    PFN_SubmitDwmBatch pfn = PLATFORM_CALL(DCompositionSubmitDWMBatch, PFN_SubmitDwmBatch);
    return pfn ? pfn(dwmChannel, batch) : c_statusNotImplemented;
}

void LogFailure(const wchar_t *pszWhat, LONG status)
{
    if (s_cLogged++ < c_cMaxLogged)
        PlatformLog::Write(L"targets: %s failed 0x%08X", pszWhat, (UINT)status);
}

// The DWM channel, made the first time; 0 when the kernel refused.
UINT DwmChannel(PFN_CreateDwmChannel pfnCreate)
{
    AcquireSRWLockExclusive(&s_lock);
    if (!s_dwmChannel)
    {
        LONG status = pfnCreate(&s_dwmChannel);
        if (status < 0 || !s_dwmChannel)
        {
            LogFailure(L"NtDCompositionCreateDwmChannel", status);
            s_dwmChannel = 0;
        }
    }
    UINT channel = s_dwmChannel;
    ReleaseSRWLockExclusive(&s_lock);
    return channel;
}
}

bool DCompTargets::Reference(HANDLE hTarget, UINT *pChannel, UINT *pHandle)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(Platform::GetOsBuild());
    PFN_CreateDwmChannel pfnCreate = PLATFORM_CALL(DCompositionCreateDwmChannel, PFN_CreateDwmChannel);
    PFN_ReferenceOnDwmChannel pfnReference =
        PLATFORM_CALL(DCompositionReferenceSharedResourceOnDwmChannel, PFN_ReferenceOnDwmChannel);
    if (!hTarget || !pFormat || !pFormat->typeVisual || !pfnCreate || !pfnReference ||
        !PLATFORM_CALL(DCompositionSubmitDWMBatch, PFN_SubmitDwmBatch))
        return false;
    UINT dwmChannel = DwmChannel(pfnCreate);
    if (!dwmChannel)
        return false;
    LONG status = pfnReference(dwmChannel, hTarget, pFormat->typeVisual, pChannel, pHandle);
    if (status < 0)
    {
        LogFailure(L"NtDCompositionReferenceSharedResourceOnDwmChannel", status);
        return false;
    }
    // The batch with the reference goes to the kernel now: the frame that retrieves it lets the reference go.
    status = SubmitBatch(dwmChannel, 0, pFormat->fSubmitBatchHasSync);
    if (status < 0)
        LogFailure(L"NtDCompositionSubmitDWMBatch", status);
    return true;
}

bool DCompTargets::SubmitOrder(UINT64 sequence)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(Platform::GetOsBuild());
    PFN_CreateDwmChannel pfnCreate = PLATFORM_CALL(DCompositionCreateDwmChannel, PFN_CreateDwmChannel);
    if (!pFormat || !pfnCreate || !PLATFORM_CALL(DCompositionSubmitDWMBatch, PFN_SubmitDwmBatch))
        return false;
    UINT dwmChannel = DwmChannel(pfnCreate);
    if (!dwmChannel)
        return false;
    LONG status = SubmitBatch(dwmChannel, sequence, pFormat->fSubmitBatchHasSync);
    if (status < 0)
    {
        LogFailure(L"NtDCompositionSubmitDWMBatch (ordered)", status);
        return false;
    }
    return true;
}

void DCompTargets::Reset()
{
    s_dwmChannel = 0;
    s_cLogged = 0;
}
