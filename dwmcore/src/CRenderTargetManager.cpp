// docs/CRenderTargetManager.md

#include "CRenderTargetManager.h"
#include "CComposition.h"
#include "CDisplayManager.h"
#include "CDisplaySet.h"
#include "CSlaveHWndRenderTarget.h"

namespace
{
// The displays of the current display set (0 also when there is none to be had).
UINT CurrentDisplayCount()
{
    const CDisplaySet *pSet = nullptr;
    if (FAILED(g_DisplayManager.GetCurrentDisplaySet(&pSet)) || !pSet)
        return 0;
    UINT cDisplays = pSet->GetDisplayCount();
    pSet->Release();
    return cDisplays;
}
}

// 0x7FF4E1012B0 CRenderTargetManager::Create
HRESULT CRenderTargetManager::Create(CComposition *pComposition, CRenderTargetManager **ppManager)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CRenderTargetManager));
    CRenderTargetManager *pManager = pv ? new (pv) CRenderTargetManager(pComposition) : nullptr;
    if (!pManager)
        return TraceHR(E_OUTOFMEMORY, 76);
    *ppManager = pManager;
    pManager->AddRef();
    return S_OK;
}

// 0x7FF4E101320 CRenderTargetManager::CRenderTargetManager
CRenderTargetManager::CRenderTargetManager(CComposition *pComposition)
    : m_pComposition(pComposition), m_targets(nullptr, 0), m_frame(0), m_cFailedFrames(0)
{
}

// 0x7FF4E11A0C4 CRenderTargetManager::~CRenderTargetManager
CRenderTargetManager::~CRenderTargetManager()
{
    ReleaseTargets();
}

// 0x7FF4E102414 CRenderTargetManager::AddRenderTarget
// An HWND target goes first, any other last.
HRESULT CRenderTargetManager::AddRenderTarget(CRenderTarget *pTarget)
{
    HRESULT hr;
    if (pTarget->IsOfType(TYPE_HWNDRENDERTARGET))
    {
        hr = m_targets.InsertAt(pTarget, 0);
        if (FAILED(hr))
            return TraceHR(hr, 478);
    }
    else
    {
        hr = m_targets.Add(pTarget);
        if (FAILED(hr))
            return TraceHR(hr, 482);
    }
    pTarget->AddRef();
    return hr;
}

// 0x7FF4E11945C CRenderTargetManager::RemoveRenderTarget
// The last target gone, the composition stops rendering.
void CRenderTargetManager::RemoveRenderTarget(CRenderTarget *pTarget)
{
    if (m_targets.Find(pTarget) >= m_targets.GetCount())
        return;
    pTarget->Release();
    m_targets.Remove(pTarget);
    if (!m_targets.GetCount())
        m_pComposition->ProcessRenderingStatus(0);
}

// 0x7FF4E11A0F8 CRenderTargetManager::ReleaseTargets
void CRenderTargetManager::ReleaseTargets()
{
    for (UINT i = 0; i < m_targets.GetCount(); i++)
        m_targets[i]->Release();
    m_pComposition->ProcessRenderingStatus(0);
    m_targets.SetCount(0);
    m_targets.ShrinkToSize(sizeof(CRenderTarget *));
}

// 0x7FF4E0B3A44 CRenderTargetManager::GetDesktopRenderTarget
// The first HWND target created as the desktop's (flag 0x10), AddRef'd; NULL if none.
CSlaveHWndRenderTarget *CRenderTargetManager::GetDesktopRenderTarget()
{
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        CRenderTarget *pTarget = m_targets[i];
        if (pTarget->IsOfType(TYPE_HWNDRENDERTARGET) &&
            static_cast<CSlaveHWndRenderTarget *>(pTarget)->IsDesktopTarget())
        {
            pTarget->AddRef();
            return static_cast<CSlaveHWndRenderTarget *>(pTarget);
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// The frame (CComposition's calls). The HWND targets (type 0x18 and its desktop subtype) render, present and wait for
// the vblank; the others only render.

static const HRESULT s_rgNoDeviceIgnore[] = { MILERR_NO_HARDWARE_DEVICE };     // 0x7FF4E17F9D8

static CSlaveHWndRenderTarget *AsHwndTarget(CRenderTarget *pTarget)
{
    return pTarget->IsOfType(TYPE_HWNDRENDERTARGET) ? static_cast<CSlaveHWndRenderTarget *>(pTarget) : nullptr;
}

// 0x7FF4E0B1734 CRenderTargetManager::ForceNewDisplayState
bool CRenderTargetManager::ForceNewDisplayState()
{
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        CSlaveHWndRenderTarget *pTarget = AsHwndTarget(m_targets[i]);
        if (pTarget && pTarget->ForceNewDisplayState())
            return true;
    }
    return false;
}

// 0x7FF4E0B1B80 CRenderTargetManager::CheckDeviceState
// Stops at the first failure or occluded output.
HRESULT CRenderTargetManager::CheckDeviceState()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        if (FAILED(hr) || hr == DXGI_STATUS_OCCLUDED)
            break;
        CSlaveHWndRenderTarget *pTarget = AsHwndTarget(m_targets[i]);
        if (pTarget)
            hr = pTarget->CheckDeviceState();
    }
    return hr;
}

// 0x7FF4E0B34D0 CRenderTargetManager::WaitForVBlank
// The first HWND target waits, unless the output is occluded. MILERR_NO_HARDWARE_DEVICE without one.
HRESULT CRenderTargetManager::WaitForVBlank()
{
    HRESULT hr = MILERR_NO_HARDWARE_DEVICE;
    if (m_pComposition->GetCompositionDeviceState() == CComposition::RenderingStatus2)
        return hr;
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        CSlaveHWndRenderTarget *pTarget = AsHwndTarget(m_targets[i]);
        if (pTarget)
        {
            hr = pTarget->WaitForVBlank();
            if (FAILED(hr) && hr != MILERR_NO_HARDWARE_DEVICE)
                MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore,
                                          ARRAYSIZE(s_rgNoDeviceIgnore), hr, 567);
            break;
        }
    }
    return hr;
}

// 0x7FF4E0C1878 CRenderTargetManager::Render
// Every target renders; the rendering errors are mapped to a rendering status. After five frames in a row with a
// failure the clients get a RenderStatus notification with it, and S_OK once rendering works again.
HRESULT CRenderTargetManager::Render(bool *pfPresent)
{
    HRESULT hr = S_OK;
    HRESULT hrFailure = S_OK;
    UINT cTargets = m_targets.GetCount();
    for (UINT i = 0; i < cTargets; i++)
    {
        bool fPresent = false;
        HRESULT hrRender = m_targets[i]->Render(&fPresent);
        if (FAILED(hrRender))
            DoStackCapture(hrRender, 193);
        hr = HandleRenderErrors(hrRender);
        if (FAILED(hr))
            return TraceHR(hr, 202);
        if (FAILED(hrRender) && IsFailedFrame(hrRender, hrRender == MILERR_DISPLAYSTATEINVALID ? CurrentDisplayCount() : 1))
            hrFailure = hrRender;
        *pfPresent |= fPresent;
    }
    if (m_targets.GetCount())
    {
        if (FAILED(hrFailure))
        {
            if (m_cFailedFrames < 5 && ++m_cFailedFrames == 5)
                hr = TraceHR(m_pComposition->NotifyRenderStatus(hrFailure), 224);
        }
        else
        {
            if (m_cFailedFrames == 5)
                hr = TraceHR(m_pComposition->NotifyRenderStatus(S_OK), 235);
            m_cFailedFrames = 0;
        }
    }
    return hr;
}

// OpenDWM (../docs/rdp-plan.md I4): whether a target's failed render counts towards the five. A display set without
// displays is a session composing before it has one (19041's RdpIdd adds its monitor once the session's DWM composes);
// its targets fail each frame with MILERR_DISPLAYSTATEINVALID, which is no rendering failure. Windows 7 counted it, and
// five such frames told dwm.exe that rendering had failed (RenderStatus, its render thread failure): composition off.
bool CRenderTargetManager::IsFailedFrame(HRESULT hrRender, UINT cDisplays)
{
    return FAILED(hrRender) && !(hrRender == MILERR_DISPLAYSTATEINVALID && cDisplays == 0);
}

// 0x7FF4E0C1B80 CRenderTargetManager::HandleRenderErrors
// Out of memory stays a failure; a lost display set is ignored; anything else is unexpected (reported and returned).
HRESULT CRenderTargetManager::HandleRenderErrors(HRESULT hr)
{
    if (FAILED(hr))
    {
        m_pComposition->ProcessRenderingStatus(CComposition::RenderingStatusFromHr(hr));
        if (hr != E_OUTOFMEMORY && !IsOOM(hr))
        {
            if (hr == MILERR_DISPLAYSTATEINVALID || hr == MILERR_NO_HARDWARE_DEVICE)
                return S_OK;
            MilUnexpectedError(hr, L"intermediate rendering error");
        }
    }
    return hr;
}

// 0x7FF4E0C2B4C CRenderTargetManager::Present
// The HWND targets present (stopping at an unexpected error); the frame number advances.
// PORT10: then the magnifier targets' Present, for a slicer's slice of the frame just presented
// (docs/magnifier-plan.md §8; 10240 presents every target, CMagnifierRenderTarget::Present 0x1800ED280). Without a
// running slicer it returns at once, so Windows 7's frame is unchanged.
HRESULT CRenderTargetManager::Present()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        CSlaveHWndRenderTarget *pTarget = AsHwndTarget(m_targets[i]);
        if (!pTarget)
            continue;
        HRESULT hrPresent = pTarget->Present();
        if (FAILED(hrPresent))
            DoStackCapture(hrPresent, 443);
        hr = HandlePresentErrors(hrPresent);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 444);
            break;
        }
    }
    if (SUCCEEDED(hr))
    {
        for (UINT i = 0; i < m_targets.GetCount(); i++)
        {
            if (m_targets[i]->IsOfType(TYPE_OFFSCREENRENDERTARGET))
                m_targets[i]->Present();
        }
    }
    AdvanceFrame();
    return hr;
}

// 0x7FF4E0C32A0 CRenderTargetManager::HandlePresentErrors
// As HandleRenderErrors, and ERROR_CANNOT_FIND_WND_CLASS stays a failure without a report.
HRESULT CRenderTargetManager::HandlePresentErrors(HRESULT hr)
{
    m_pComposition->ProcessRenderingStatus(CComposition::RenderingStatusFromHr(hr));
    if (FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_CANNOT_FIND_WND_CLASS) && hr != E_OUTOFMEMORY && !IsOOM(hr))
    {
        if (hr == MILERR_DISPLAYSTATEINVALID || hr == MILERR_NO_HARDWARE_DEVICE)
            return S_OK;
        MilUnexpectedError(hr, L"presentation error");
    }
    return hr;
}

// 0x7FF4E0C3560 CRenderTargetManager::AdvanceFrame
void CRenderTargetManager::AdvanceFrame()
{
    m_frame++;
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        CSlaveHWndRenderTarget *pTarget = AsHwndTarget(m_targets[i]);
        if (pTarget)
            pTarget->AdvanceFrame(m_frame);
    }
}

// 0x7FF4E0F7154 CRenderTargetManager::DestroyReleasedVideoMemoryResources
void CRenderTargetManager::DestroyReleasedVideoMemoryResources()
{
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        CSlaveHWndRenderTarget *pTarget = AsHwndTarget(m_targets[i]);
        if (pTarget)
            pTarget->DestroyReleasedVideoMemoryResources();
    }
}

// 0x7FF4E1172A4 CRenderTargetManager::TryReleaseNonResidentVideoMemoryResources
void CRenderTargetManager::TryReleaseNonResidentVideoMemoryResources()
{
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        CSlaveHWndRenderTarget *pTarget = AsHwndTarget(m_targets[i]);
        if (pTarget)
            pTarget->TryReleaseNonResidentVideoMemoryResources();
    }
}

// 0x7FF4E0FD928 CRenderTargetManager::ReleaseTargetsForDisplayChange
HRESULT CRenderTargetManager::ReleaseTargetsForDisplayChange()
{
    for (UINT i = 0; i < m_targets.GetCount(); i++)
        m_targets[i]->ReleaseTargetForDisplayChange();
    return S_OK;
}

// 0x7FF4E11AA8C CRenderTargetManager::NotifyInvalidDisplaySet
HRESULT CRenderTargetManager::NotifyInvalidDisplaySet()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_targets.GetCount(); i++)
    {
        hr = m_targets[i]->NotifyInvalidDisplaySet();
        if (FAILED(hr))
            return TraceHR(hr, 161);
    }
    return hr;
}
