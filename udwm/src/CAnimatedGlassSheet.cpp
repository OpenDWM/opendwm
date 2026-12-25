#include "CAnimatedGlassSheet.h"
#include "CBitmapSource.h"
#include "CDesktopManager.h"
#include "CMeshImage.h"
#include "CTopLevelWindow.h"
#include "Globals.h"
#include "UdwmEtw.h"
#include "platform/FrameMetrics.h"

#include <math.h>

const LONG c_unset = 0x7FFFFFFF;    // a segment margin or size that is not set

// 0x7FF72FDC96C CAnimatedGlassSheet::CAnimatedGlassSheet
// The allocation is zeroed (HeapNew), which the original relies on for the animation fields.
CAnimatedGlassSheet::CAnimatedGlassSheet()
{
}

// 0x7FF72FDC9D4 CAnimatedGlassSheet::~CAnimatedGlassSheet
CAnimatedGlassSheet::~CAnimatedGlassSheet()
{
    UnRegisterGlobalTimer();
    for (UINT i = 0; i < ARRAYSIZE(m_rgpFrameImages); i++)
        ReleaseInterface(m_rgpFrameImages[i]);
    ReleaseInterface(m_pEnvImage);
    ReleaseInterface(m_pAlphaTimeline);
    ReleaseInterface(m_pRectTimeline);
}

// 0x7FF72FDCA68 CAnimatedGlassSheet::Initialize
// The 12 frame segments: parts 15..22 are the inner ring, 23..26 the outer one.
HRESULT CAnimatedGlassSheet::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CMesh2DVisual::Initialize(pChannel);
    UINT line = 0x48;
    if (SUCCEEDED(hr))
    {
        CTopLevelWindow::WindowFrame *pFrame = CTopLevelWindow::s_rgpwfWindowFrames[0];
        for (UINT i = 0; i < 12; i++)
        {
            hr = CMeshImage::Create(pChannel, &m_rgpFrameImages[i]);
            if (FAILED(hr))
            {
                line = 0x8E;
                break;
            }
            AddMeshImage(m_rgpFrameImages[i]);
            m_rgpFrameImages[i]->SetBitmapSource(CTopLevelWindow::GetWindowFramePart(pFrame, 15 + i));
        }
        if (SUCCEEDED(hr))
        {
            LayOutFrame(CDesktopManager::s_pDesktopManagerInstance->m_dpiScaleX);
            hr = CMeshImage::Create(pChannel, &m_pEnvImage);
            if (SUCCEEDED(hr))
            {
                m_pEnvImage->SetBitmapSource(CTopLevelWindow::GetWindowFramePart(pFrame, 0));
                AddMeshImage(m_pEnvImage);
                return hr;
            }
            line = 0xAF;
        }
    }
    MilTrace(hr, line);
    RemoveAllMeshImages();
    return hr;
}

// In the original, part of Initialize. Lays the frame's segments around the sheet's rectangle
// (docs/CAnimatedGlassSheet.md, the segment table), their sizes the parts' bitmaps scaled to the DPI. PORT10: again when
// the sheet goes to a monitor of another DPI (AdjustTargetRect; docs/dpi-plan.md).
void CAnimatedGlassSheet::LayOutFrame(double scale)
{
    m_scale = scale;
    CTopLevelWindow::WindowFrame *pFrame = CTopLevelWindow::s_rgpwfWindowFrames[0];
    int cx[12], cy[12];
    for (UINT i = 0; i < 12; i++)
    {
        CBitmapSource *pPart = CTopLevelWindow::GetWindowFramePart(pFrame, 15 + i);
        cx[i] = (int)((double)pPart->m_cx * scale);
        cy[i] = (int)((double)pPart->m_cy * scale);
    }

    m_outerInsets.cxLeftWidth = cx[8] + cx[2];
    m_outerInsets.cxRightWidth = cx[3] + cx[9];
    m_outerInsets.cyTopHeight = cy[10] + cy[1];
    m_outerInsets.cyBottomHeight = cy[6] + cy[11];
    m_insets.cxLeftWidth = cx[2];
    m_insets.cxRightWidth = cx[3];
    m_insets.cyTopHeight = cy[1];
    m_insets.cyBottomHeight = cy[6];

    // { inset from parent (left, right, top, bottom), cx, cy }; c_unset leaves the value (and the margin)
    // open. Records 7 (right) and 9 (top) use the sizes the original uses.
    struct Segment
    {
        MARGINS inset;
        LONG cx, cy;
    };
    const Segment segments[12] = {
        { { -cx[0], c_unset, -cy[0], c_unset }, cx[0], cy[0] },
        { { 0, 0, -cy[1], c_unset }, c_unset, cy[1] },
        { { c_unset, -cx[2], -cy[2], c_unset }, cx[2], cy[2] },
        { { -cx[3], c_unset, 0, 0 }, cx[3], c_unset },
        { { c_unset, -cx[4], 0, 0 }, cx[4], c_unset },
        { { -cx[5], c_unset, c_unset, -cy[5] }, cx[5], cy[5] },
        { { 0, 0, c_unset, -cy[6] }, c_unset, cy[6] },
        { { c_unset, -cy[6], c_unset, -cy[7] }, cx[7], cy[7] },
        { { -(cx[0] + cx[8]), c_unset, -cy[0], -cy[5] }, cx[8], c_unset },
        { { c_unset, -(cx[4] + cx[9]), -cy[1], -cy[6] }, cx[9], c_unset },
        { { -(cx[0] + cx[8]), -(cx[9] + cx[2]), -(cy[10] + cy[1]), c_unset }, c_unset, cy[10] },
        { { -(cx[5] + cx[8]), -(cx[7] + cx[9]), c_unset, -(cy[6] + cy[11]) }, c_unset, cy[11] },
    };

    for (UINT i = 0; i < 12; i++)
    {
        CMeshImage *pImage = m_rgpFrameImages[i];
        const Segment &segment = segments[i];
        pImage->SetInsetFromParent(segment.inset);
        if (segment.cx != c_unset)
        {
            SIZE size = { segment.cx, pImage->m_size.cy };
            pImage->SetSize(size);
        }
        if (segment.cy != c_unset)
        {
            SIZE size = { pImage->m_size.cx, segment.cy };
            pImage->SetSize(size);
        }
        pImage->SetHiddenMargins((segment.inset.cxLeftWidth == c_unset ? 1 : 0)
                                 | (segment.inset.cxRightWidth == c_unset ? 2 : 0)
                                 | (segment.inset.cyTopHeight == c_unset ? 4 : 0)
                                 | (segment.inset.cyBottomHeight == c_unset ? 8 : 0));
    }
}

// 0x7FF72FDCFD0 CAnimatedGlassSheet::Hide
void CAnimatedGlassSheet::Hide()
{
    SetOpacity(0.0);
    SIZE size = { 0, 0 };
    SetSize(&size);
}

// 0x7FF72FDD000 CAnimatedGlassSheet::StopAnimation
// A finished fade to 0 hides the sheet.
HRESULT CAnimatedGlassSheet::StopAnimation()
{
    UnRegisterGlobalTimer();
    if (m_pRectTimeline)
    {
        ReleaseInterface(m_pRectTimeline);
        if (McGenEventEnabled(UdwmGlassSheetAnimation_End))
            Template_dddd(&UdwmGlassSheetAnimation_End, m_rcTarget.left, m_rcTarget.top, m_rcTarget.right,
                          m_rcTarget.bottom);
    }
    if (m_pAlphaTimeline && fabsf(m_alphaTo - 0.0f) < c_flTimelineEpsilon)
    {
        Hide();
        EtwDescriptorEvent(UdwmGlassSheetFadeOut_End);
    }
    ReleaseInterface(m_pAlphaTimeline);
    return S_OK;
}

// 0x7FF72FDD150 CAnimatedGlassSheet::StartRectAnimation
HRESULT CAnimatedGlassSheet::StartRectAnimation(const RECT *prcFrom, const RECT *prcTo, float duration)
{
    ReleaseInterface(m_pRectTimeline);
    m_pRectTimeline = HeapNew<CTimeline<float>>((double)duration, 0.0f, 1.0f, 0);
    HRESULT hr;
    if (!m_pRectTimeline)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0xFA);
    }
    else
    {
        m_rcFrom = *prcFrom;
        m_rcTarget = *prcTo;
        hr = RegisterGlobalTimer();
        if (SUCCEEDED(hr))
        {
            AdjustTargetRect();
            return hr;
        }
        MilTrace(hr, 0xFF);
    }
    StopAnimation();
    return hr;
}

// 0x7FF72FDD270 CAnimatedGlassSheet::StartAlphaAnimation
HRESULT CAnimatedGlassSheet::StartAlphaAnimation(float from, float to, float duration)
{
    ReleaseInterface(m_pAlphaTimeline);
    m_pAlphaTimeline = HeapNew<CTimeline<float>>((double)duration, from, to - from, 0);
    HRESULT hr;
    if (!m_pAlphaTimeline)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x11F);
    }
    else
    {
        m_alphaFrom = from;
        m_alphaTo = to;
        hr = RegisterGlobalTimer();
        if (SUCCEEDED(hr))
            return hr;
        MilTrace(hr, 0x124);
    }
    StopAnimation();
    return hr;
}

// 0x7FF72FDD370 CAnimatedGlassSheet::UpdateRectAnimation
// A new target restarts the animation from where the sheet is now.
HRESULT CAnimatedGlassSheet::UpdateRectAnimation(const RECT *prcTo, float duration)
{
    if (EqualRect(prcTo, &m_rcTarget))
        return S_OK;
    RECT rcFrom = { m_offset.x, m_offset.y, m_offset.x + m_size.cx, m_offset.y + m_size.cy };
    HRESULT hr = StartRectAnimation(&rcFrom, prcTo, duration);
    if (FAILED(hr))
        MilTrace(hr, 0x143);
    return hr;
}

// 0x7FF72FDD41C CAnimatedGlassSheet::UpdateAlphaAnimation
HRESULT CAnimatedGlassSheet::UpdateAlphaAnimation(float to, float duration)
{
    HRESULT hr = StartAlphaAnimation((float)m_opacity, to, duration);
    if (FAILED(hr))
        MilTrace(hr, 0x154);
    return hr;
}

// 0x7FF72FDD464 CAnimatedGlassSheet::RegisterGlobalTimer
HRESULT CAnimatedGlassSheet::RegisterGlobalTimer()
{
    HRESULT hr = S_OK;
    if (!m_fTimerRegistered)
    {
        hr = CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
        if (SUCCEEDED(hr))
            m_fTimerRegistered = 1;
        else
            MilTrace(hr, 0x165);
    }
    return hr;
}

// 0x7FF72FDD4BC CAnimatedGlassSheet::UnRegisterGlobalTimer
HRESULT CAnimatedGlassSheet::UnRegisterGlobalTimer()
{
    if (m_fTimerRegistered)
    {
        CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
        m_fTimerRegistered = 0;
    }
    return S_OK;
}

// 0x7FF72FDD4E8 CAnimatedGlassSheet::ClampValue
LONG CAnimatedGlassSheet::ClampValue(LONG a, LONG b, LONG value)
{
    LONG lo = a, hi = b;
    if (b < a)
    {
        lo = b;
        hi = a;
    }
    if (value <= lo)
        return lo;
    return value >= hi ? hi : value;
}

// 0x7FF72FDD50C CAnimatedGlassSheet::UpdateTransition
// One clock tick: the opacity, then the rectangle (each edge interpolated in single precision and kept between
// its two end points). Stops when both timelines are done.
HRESULT CAnimatedGlassSheet::UpdateTransition()
{
    if (m_pAlphaTimeline)
    {
        float alpha;
        if (m_pAlphaTimeline->IsFinished())
        {
            alpha = m_alphaTo;
            ReleaseInterface(m_pAlphaTimeline);
            if (fabsf(m_alphaTo - 0.0f) < c_flTimelineEpsilon)
                EtwDescriptorEvent(UdwmGlassSheetFadeOut_End);
        }
        else
        {
            alpha = m_pAlphaTimeline->GetCurrentValue();
        }
        OnAlphaUpdated(alpha);
    }
    if (m_pRectTimeline)
    {
        if (m_pRectTimeline->IsFinished())
        {
            OnRectUpdated(&m_rcAdjusted);
            ReleaseInterface(m_pRectTimeline);
            if (McGenEventEnabled(UdwmGlassSheetAnimation_End))
                Template_dddd(&UdwmGlassSheetAnimation_End, m_rcTarget.left, m_rcTarget.top, m_rcTarget.right,
                              m_rcTarget.bottom);
        }
        else
        {
            float t = m_pRectTimeline->GetCurrentValue();
            const LONG *pFrom = &m_rcFrom.left;
            const LONG *pTo = &m_rcAdjusted.left;
            RECT rc;
            LONG *pOut = &rc.left;
            for (UINT i = 0; i < 4; i++)
            {
                if (pFrom[i] == pTo[i])
                    pOut[i] = pTo[i];
                else
                    pOut[i] = ClampValue(pFrom[i], pTo[i],
                                         (int)((1.0f - t) * (float)pFrom[i] + (float)pTo[i] * t));
            }
            OnRectUpdated(&rc);
        }
    }
    if (!m_pRectTimeline && !m_pAlphaTimeline)
        StopAnimation();
    return S_OK;
}

// 0x7FF72FDD824 CAnimatedGlassSheet::OnRectUpdated
void CAnimatedGlassSheet::OnRectUpdated(const RECT *prc)
{
    POINT pt = { prc->left, prc->top };
    SetOffset(&pt);
    SIZE size = { prc->right - prc->left, prc->bottom - prc->top };
    if (size.cx < 0)
        size.cx = 0;
    if (size.cy < 0)
        size.cy = 0;
    SetSize(&size);
    OnEnvironmentMapUpdated(prc);
}

// 0x7FF72FDD894 CAnimatedGlassSheet::OnAlphaUpdated
void CAnimatedGlassSheet::OnAlphaUpdated(float alpha)
{
    SetOpacity(alpha);
}

// 0x7FF72FDD8A8 CAnimatedGlassSheet::OnEnvironmentMapUpdated
// The environment map is the whole virtual desktop, placed so the sheet shows the part under it; the glass is
// clipped to a round rect (4 x 4 corners) over the sheet and its frame.
void CAnimatedGlassSheet::OnEnvironmentMapUpdated(const RECT *prc)
{
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    MilPointAndSizeL viewport = { pDesk->m_vsLeft, pDesk->m_vsTop, pDesk->m_vsWidth, pDesk->m_vsHeight };
    LONG left = prc->left;
    if (m_fMirrored)
    {
        LONG cx = prc->right - prc->left;
        if (cx < 0)
            cx = 0;
        left = 2 * viewport.X - cx - left + viewport.Width - 1;
    }
    viewport.X -= left;
    viewport.Y -= prc->top;
    m_pEnvImage->SetViewPort(&viewport);

    LONG x0 = -m_insets.cxLeftWidth;
    LONG y0 = -m_insets.cyTopHeight;
    LONG cx = prc->right - prc->left;
    if (cx < 0)
        cx = 0;
    LONG x1 = m_insets.cxRightWidth + cx;
    if (x0 > x1)
        x1 = -m_insets.cxLeftWidth;
    LONG cy = prc->bottom - prc->top;
    if (cy < 0)
        cy = 0;
    LONG y1 = m_insets.cyBottomHeight + cy;
    if (y0 > y1)
        y1 = -m_insets.cyTopHeight;

    // GDI's coordinate limits (2^27).
    auto clamp = [](LONG v) { return v < -134217728 ? -134217728 : v > 0x7FFFFFF ? 0x7FFFFFF : v; };
    SetLastError(0);
    HRGN hrgn = CreateRoundRectRgn(clamp(x0), clamp(y0), clamp(x1 + 1), clamp(y1 + 1), 4, 4);
    if (hrgn)
    {
        m_pEnvImage->SetGeometry(hrgn);
        DeleteObject(hrgn);
    }
    else
    {
        MilTrace(HrFromLastErrorCheckQuota(), 0x23B);
    }
}

// 0x7FF72FDDA78 CAnimatedGlassSheet::AdjustTargetRect
// Edges on the work area's edges move 8 pixels (DPI-scaled) inwards; then the frame's thickness is taken off, so
// the frame ends where the target rectangle does.
HRESULT CAnimatedGlassSheet::AdjustTargetRect()
{
    m_rcAdjusted = m_rcTarget;
    HMONITOR hMonitor = MonitorFromRect(&m_rcTarget, MONITOR_DEFAULTTONULL);
    if (!hMonitor)
        return S_OK;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    SetLastError(0);
    if (!GetMonitorInfoW(hMonitor, &mi))
    {
        HRESULT hr = HrFromLastError();
        MilTrace(hr, 0x251);
        return hr;
    }
    const double scale = FrameMetrics::MonitorScale(hMonitor);
    if (scale != m_scale)
        LayOutFrame(scale);
    if (mi.rcWork.left == m_rcAdjusted.left)
        m_rcAdjusted.left -= (int)(scale * -8.0);
    if (mi.rcWork.right == m_rcAdjusted.right)
        m_rcAdjusted.right -= (int)(scale * 8.0);
    if (mi.rcWork.top == m_rcAdjusted.top)
        m_rcAdjusted.top -= (int)(scale * -8.0);
    if (mi.rcWork.bottom == m_rcAdjusted.bottom)
        m_rcAdjusted.bottom -= (int)(scale * 8.0);
    m_rcAdjusted.left += m_insets.cxLeftWidth;
    m_rcAdjusted.right -= m_insets.cxRightWidth;
    m_rcAdjusted.top += m_insets.cyTopHeight;
    m_rcAdjusted.bottom -= m_insets.cyBottomHeight;
    return S_OK;
}

// 0x7FF72FDDC18 CAnimatedGlassSheet::ValidateVisual
HRESULT CAnimatedGlassSheet::ValidateVisual()
{
    if (m_dirtyFlags & VISUAL_DIRTY_TRANSITION)
    {
        UpdateTransition();
        m_dirtyFlags &= ~VISUAL_DIRTY_TRANSITION;
    }
    HRESULT hr = CVisual::ValidateVisual();
    if (FAILED(hr))
        MilTrace(hr, 0x287);
    return hr;
}

// 0x7FF72FDE260 CRippleEffect::OnGlobalTimeUpdated (folded with CAnimatedGlassSheet's)
HRESULT CAnimatedGlassSheet::OnGlobalTimeUpdated()
{
    SetDirtyFlags(VISUAL_DIRTY_TRANSITION);
    return S_OK;
}
