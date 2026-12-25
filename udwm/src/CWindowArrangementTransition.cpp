#include "CWindowArrangementTransition.h"
#include "CAnimatedGlassSheet.h"
#include "CDesktopManager.h"
#include "CFlip3D.h"
#include "CLivePreview.h"
#include "CRippleEffect.h"
#include "CTopLevelWindow.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "DwmMessages.h"
#include "Globals.h"
#include "UdwmEtw.h"

// With animations off every step still runs, over a microsecond.
const float c_durationInstant = 0.000001f;

// 0x7FF72FDE27C CWindowArrangementTransition::CWindowArrangementTransition
CWindowArrangementTransition::CWindowArrangementTransition()
    : m_pSheet(nullptr), m_pRipple(nullptr), m_hwnd(nullptr), m_fActive(0)
{
}

// 0x7FF72FDE298 CWindowArrangementTransition::~CWindowArrangementTransition
CWindowArrangementTransition::~CWindowArrangementTransition()
{
    ReleaseInterface(m_pSheet);
    ReleaseInterface(m_pRipple);
}

// 0x7FF72FDE2C8 CWindowArrangementTransition::EnsureAnimationObjects
HRESULT CWindowArrangementTransition::EnsureAnimationObjects()
{
    HRESULT hr = S_OK;
    MIL_CHANNEL__ *pChannel = CDesktopManager::s_pDesktopManagerInstance->m_pChannel;
    if (!m_pSheet)
    {
        CAnimatedGlassSheet *pSheet = HeapNew<CAnimatedGlassSheet>();
        if (!pSheet)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0xF);
        }
        else
        {
            hr = pSheet->Initialize(pChannel);
            if (SUCCEEDED(hr))
            {
                m_pSheet = pSheet;
            }
            else
            {
                MilTrace(hr, 0xF);
                pSheet->Release();
            }
        }
        if (FAILED(hr))
        {
            MilTrace(hr, 0x2A);
            return hr;
        }
    }
    if (!m_pRipple)
    {
        CRippleEffect *pRipple = HeapNew<CRippleEffect>();
        if (!pRipple)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0xF);
        }
        else
        {
            hr = pRipple->Initialize(pChannel);
            if (SUCCEEDED(hr))
            {
                m_pRipple = pRipple;
            }
            else
            {
                MilTrace(hr, 0xF);
                pRipple->Release();
            }
        }
        if (FAILED(hr))
            MilTrace(hr, 0x2F);
    }
    return hr;
}

// 0x7FF72FDE470 CWindowArrangementTransition::OnWindowArrangementStart
// The sheet goes right under the window visual and the ripple right over it.
HRESULT CWindowArrangementTransition::OnWindowArrangementStart(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage)
{
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    CWindowData *pWindowData = pDesk->m_pWindowList->FindWindowDataByHwnd(pMessage->hwnd);
    CVisual *pParent = pDesk->m_pSceneRootVisual;
    m_fActive = 0;
    if (!pWindowData || !ShouldShowTransition(pWindowData))
        return S_OK;

    HRESULT hr = EnsureAnimationObjects();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4E);
        return hr;
    }
    if (FAILED(hr = pParent->RemoveChild(m_pSheet)))
    {
        MilTrace(hr, 0x53);
        return hr;
    }
    if (FAILED(hr = pParent->RemoveChild(m_pRipple)))
    {
        MilTrace(hr, 0x54);
        return hr;
    }
    if (FAILED(hr = pParent->InsertChildBefore(m_pSheet, pWindowData->m_pTopLevel)))
    {
        MilTrace(hr, 0x55);
        return hr;
    }
    if (FAILED(hr = pParent->InsertChildAfter(m_pRipple, pWindowData->m_pTopLevel)))
    {
        MilTrace(hr, 0x56);
        return hr;
    }

    RECT rcFrom = { pMessage->ptGrab.x, pMessage->ptGrab.y, pMessage->ptGrab.x, pMessage->ptGrab.y };
    if (!pDesk->m_bMinAnimateEnabled)
    {
        if (FAILED(hr = m_pSheet->StartRectAnimation(&rcFrom, &pMessage->rcTarget, c_durationInstant)))
        {
            MilTrace(hr, 0x6B);
            return hr;
        }
        if (FAILED(hr = m_pSheet->UpdateAlphaAnimation(1.0f, c_durationInstant)))
        {
            MilTrace(hr, 0x6C);
            return hr;
        }
    }
    else
    {
        if (FAILED(hr = m_pSheet->StartRectAnimation(&rcFrom, &pMessage->rcTarget, 0.2f)))
        {
            MilTrace(hr, 0x5E);
            return hr;
        }
        if (FAILED(hr = m_pSheet->UpdateAlphaAnimation(1.0f, 0.1f)))
        {
            MilTrace(hr, 0x5F);
            return hr;
        }
        if (FAILED(hr = m_pRipple->Start(&pMessage->ptGrab, CLivePreview::ms_animationDuration_NormalToGlass)))
        {
            MilTrace(hr, 0x60);
            return hr;
        }
    }
    EtwDescriptorEvent(UdwmGlassSheetAnimation_Start);
    EtwDescriptorEvent(UdwmRippleAnimation_Start);
    m_fActive = 1;
    m_hwnd = pMessage->hwnd;
    return hr;
}

// 0x7FF72FDE73C CWindowArrangementTransition::OnWindowArrangementContinue
// The snap target changed while dragging.
HRESULT CWindowArrangementTransition::OnWindowArrangementContinue(
    const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage)
{
    HRESULT hr = S_OK;
    if (!m_fActive)
        return hr;
    if (CDesktopManager::s_pDesktopManagerInstance->m_bMinAnimateEnabled)
    {
        if (FAILED(hr = m_pSheet->UpdateRectAnimation(&pMessage->rcTarget, 0.2f)))
        {
            MilTrace(hr, 0x88);
            return hr;
        }
    }
    else if (FAILED(hr = m_pSheet->UpdateRectAnimation(&pMessage->rcTarget, c_durationInstant)))
    {
        MilTrace(hr, 0x8C);
        return hr;
    }
    EtwDescriptorEvent(UdwmGlassSheetAnimation_Update);
    return hr;
}

// 0x7FF72FDE808 CWindowArrangementTransition::OnWindowArrangementEnd
// The sheet fades out; StopAnimation hides it once the fade is done.
HRESULT CWindowArrangementTransition::OnWindowArrangementEnd(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage)
{
    UNREFERENCED_PARAMETER(pMessage);
    HRESULT hr = S_OK;
    if (!m_fActive)
        return hr;
    if (CDesktopManager::s_pDesktopManagerInstance->m_bMinAnimateEnabled)
    {
        if (FAILED(hr = m_pSheet->UpdateAlphaAnimation(0.0f, 0.2f)))
        {
            MilTrace(hr, 0xA5);
            return hr;
        }
    }
    else if (FAILED(hr = m_pSheet->UpdateAlphaAnimation(0.0f, c_durationInstant)))
    {
        MilTrace(hr, 0xA9);
        return hr;
    }
    m_hwnd = nullptr;
    m_fActive = 0;
    EtwDescriptorEvent(UdwmGlassSheetFadeOut_Start);
    return hr;
}

// 0x7FF72FDE8E8 CWindowArrangementTransition::OnWindowDestroyed
HRESULT CWindowArrangementTransition::OnWindowDestroyed()
{
    if (m_pSheet)
    {
        m_pSheet->StopAnimation();
        m_pSheet->Hide();
    }
    if (m_pRipple)
        m_pRipple->Stop();
    m_hwnd = nullptr;
    return S_OK;
}

// 0x7FF72FDE928 CWindowArrangementTransition::ShouldShowTransition
// Not for windows without transitions or animations, hidden windows, during startup, in Flip3D, or for a window
// Aero Peek is showing.
bool CWindowArrangementTransition::ShouldShowTransition(CWindowData *pWindowData)
{
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    BYTE flags = pWindowData->m_flags0;
    if (flags & (WD0_TRANSITIONS_DISABLED | WD0_ANIMATIONS_DISABLED))
        return false;
    if ((pDesk->m_startupFlags0 & DWM_PREF_STARTUP_IN_PROGRESS) || !(flags & WD0_VISIBLE) || pDesk->m_pFlip3D->m_state)
        return false;
    CLivePreview *pLivePreview = pDesk->m_pLivePreview;
    if (pLivePreview->m_fActive && pLivePreview->_IsInLivePreview(pWindowData))
        return false;
    return true;
}
