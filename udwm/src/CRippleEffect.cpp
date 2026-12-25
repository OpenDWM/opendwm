#include "CRippleEffect.h"
#include "CAnimatedGlassSheet.h"
#include "CBitmapSource.h"
#include "CDesktopManager.h"
#include "CImage.h"
#include "CTopLevelWindow.h"
#include "Globals.h"
#include "UdwmEtw.h"
#include "platform/FrameMetrics.h"

const int c_iRippleThemePart = 69;
const UINT c_cRippleFrames = 12;

// 0x7FF72FDDCE8 CRippleEffect::CRippleEffect
CRippleEffect::CRippleEffect()
{
}

// 0x7FF72FDDD50 CRippleEffect::~CRippleEffect
CRippleEffect::~CRippleEffect()
{
    Stop();
    for (UINT i = 0; i < c_cRippleFrames; i++)
        ReleaseInterface(m_rgpFrames[i]);
    ReleaseInterface(m_pImage);
}

// 0x7FF72FDDDC4 CRippleEffect::Initialize
HRESULT CRippleEffect::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2E);
        return hr;
    }
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    hr = CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(pDesk->m_hThemeDWM, c_iRippleThemePart, c_cRippleFrames,
                                                           nullptr, m_rgpFrames);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x33);
        return hr;
    }
    hr = CImage::Create(pChannel, &m_pImage);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3B);
        return hr;
    }
    hr = AddChild(m_pImage, true);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3C);
        return hr;
    }
    return hr;
}

// 0x7FF72FDDF10 CRippleEffect::Start
// Centres the flip-book on the point and plays it once over the duration.
HRESULT CRippleEffect::Start(const POINT *ppt, float duration)
{
    HRESULT hr;
    if (!ppt)
    {
        hr = E_POINTER;
        MilTrace(hr, 0x4E);
    }
    else
    {
        ReleaseInterface(m_pTimeline);
        m_pTimeline = HeapNew<CTimeline<float>>((double)duration, 0.0f, 1.0f, 0);
        if (!m_pTimeline)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x56);
        }
        else
        {
            hr = RegisterGlobalTimer();
            if (SUCCEEDED(hr))
            {
                m_ptOrigin = *ppt;
                // The size is set once by the original's Initialize. PORT10: by the DPI of the point's monitor.
                const double scale = FrameMetrics::MonitorScale(MonitorFromPoint(m_ptOrigin, MONITOR_DEFAULTTONEAREST));
                m_sizeFrame.cx = (int)((double)m_rgpFrames[0]->m_cx * scale);
                m_sizeFrame.cy = (int)((double)m_rgpFrames[0]->m_cy * scale);
                m_pImage->SetSize(&m_sizeFrame);
                m_duration = duration;
                m_pImage->SetInsetFromParentLeft(m_ptOrigin.x - m_sizeFrame.cx / 2);
                m_pImage->SetInsetFromParentTop(m_ptOrigin.y - m_sizeFrame.cy / 2);
                SetOpacity(1.0);
                return hr;
            }
            MilTrace(hr, 0x58);
        }
    }
    Stop();
    return hr;
}

// 0x7FF72FDE08C CRippleEffect::Stop
HRESULT CRippleEffect::Stop()
{
    UnRegisterGlobalTimer();
    ReleaseInterface(m_pTimeline);
    SetOpacity(0.0);
    return S_OK;
}

// 0x7FF72FDE0D0 CRippleEffect::RegisterGlobalTimer
HRESULT CRippleEffect::RegisterGlobalTimer()
{
    HRESULT hr = S_OK;
    if (!m_fTimerRegistered)
    {
        hr = CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
        if (SUCCEEDED(hr))
            m_fTimerRegistered = 1;
        else
            MilTrace(hr, 0x88);
    }
    return hr;
}

// 0x7FF72FDE128 CRippleEffect::UnRegisterGlobalTimer
HRESULT CRippleEffect::UnRegisterGlobalTimer()
{
    if (m_fTimerRegistered)
    {
        CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
        m_fTimerRegistered = 0;
    }
    return S_OK;
}

// 0x7FF72FDE154 CRippleEffect::UpdateTransition
// Shows the frame for the timeline's progress; the last frame stays until Stop hides the ripple.
HRESULT CRippleEffect::UpdateTransition()
{
    // The original assumes a timeline; a Stop between the clock tick and the validation (OnWindowDestroyed)
    // would leave the dirty bit set without one.
    if (!m_pTimeline)
        return S_OK;
    UINT frame = (UINT)(int)(m_pTimeline->GetCurrentValue() * 12.0f);
    if (frame >= c_cRippleFrames)
        frame = c_cRippleFrames - 1;
    m_pImage->SetBitmapSource(m_rgpFrames[frame]);
    if (m_pTimeline->IsFinished())
    {
        Stop();
        EtwDescriptorEvent(UdwmRippleAnimation_End);
    }
    return S_OK;
}

// 0x7FF72FDE20C CRippleEffect::ValidateVisual
HRESULT CRippleEffect::ValidateVisual()
{
    if (m_dirtyFlags & VISUAL_DIRTY_TRANSITION)
    {
        UpdateTransition();
        m_dirtyFlags &= ~VISUAL_DIRTY_TRANSITION;
    }
    HRESULT hr = CVisual::ValidateVisual();
    if (FAILED(hr))
        MilTrace(hr, 0xCA);
    return hr;
}

// 0x7FF72FDE260 CRippleEffect::OnGlobalTimeUpdated
HRESULT CRippleEffect::OnGlobalTimeUpdated()
{
    SetDirtyFlags(VISUAL_DIRTY_TRANSITION);
    return S_OK;
}
