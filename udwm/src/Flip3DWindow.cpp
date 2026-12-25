#include "Flip3DWindow.h"
#include "CDesktopManager.h"
#include "CFlip3D.h"
#include "CLivePreview.h"
#include "CTopLevelWindow3D.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "Globals.h"

#include <math.h>

extern "C" BOOL WINAPI GetWindowMinimizeRect(HWND hwnd, RECT *prc);

// 0x7FF72FD5630 Flip3DWindow::Flip3DWindow
// The original leaves +0x38..+0x4B uninitialized; everything is zeroed here.
Flip3DWindow::Flip3DWindow()
    : m_link(), m_pWindowData(nullptr), m_rc2D(), m_pos(0.0f, 0.0f, 0.0f), m_extent(), m_size(), m_rcMinimize(),
      m_depth(0x7FFFFFFF), m_pSWR(nullptr), m_fInView(0), m_fMirrored(0)
{
}

// 0x7FF72FD5694 Flip3DWindow::~Flip3DWindow
Flip3DWindow::~Flip3DWindow()
{
    ReleaseInterface(m_pSWR);
}

// 0x7FF72FD56C8 Flip3DWindow::EnsureResources
// The window's 3D model (an SWR of feathered meshes); *ppModel gets a reference.
HRESULT Flip3DWindow::EnsureResources(bool fMirrored, CResource **ppModel)
{
    m_fMirrored = fMirrored;
    HRESULT hr;
    if (!m_pSWR)
    {
        hr = CSecondaryWindowRepresentation::Create(SWRUsage::Model3D | SWRUsage::Mesh3D, this, m_pWindowData, &m_pSWR);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xBFF);
            return hr;
        }
    }
    hr = m_pSWR->GetModel3D(ppModel);
    if (FAILED(hr))
        MilTrace(hr, 0xC02);
    return hr;
}

// 0x7FF72FD574C Flip3DWindow::OnOriginalRectUpdated
// The window's place in the desktop layout (the taskbar button when minimized) and its size in the 3D layout,
// both in world units.
void Flip3DWindow::OnOriginalRectUpdated(CFlip3D *pFlip3D, const CSecondaryWindowRepresentation *pSWR)
{
    if (!pSWR)
        pSWR = m_pSWR;
    if (pSWR)
    {
        D2DVector2 offset, scale;
        GetMonitorToWorldTransform(&offset, &scale, &pFlip3D->m_workArea);
        RECT rc = pSWR->GetRelativeWindowRect();
        LONG cx = rc.right - rc.left < 0 ? 0 : rc.right - rc.left;
        LONG cy = rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top;
        float w = (float)cx;
        float h = (float)cy;
        m_size.x = w;
        m_size.y = h;
        if (m_pWindowData->IsMinimized())
        {
            if (!GetWindowMinimizeRect(m_pWindowData->m_hwnd, &m_rcMinimize))
                memset(&m_rcMinimize, 0, sizeof(m_rcMinimize));
            CTopLevelWindow3D::GetFinalMinRect(&m_rcMinimize, m_size.y / m_size.x, &m_rc2D);
        }
        else
        {
            if (m_pWindowData->m_hwnd == Desk()->m_pWindowList->m_hwndShell)
            {
                m_rc2D.X = 0.0f;
                m_rc2D.Y = 0.0f;
            }
            else
            {
                POINT ptOffset = pSWR->GetSourceOffset();
                m_rc2D.X = (float)rc.left + (float)ptOffset.x;
                m_rc2D.Y = (float)rc.top + (float)ptOffset.y;
            }
            m_rc2D.Width = w;
            m_rc2D.Height = h;
        }
        CFlip3D::NormalizeWindowSize(&m_size, &pFlip3D->m_workArea);
        if (m_fMirrored)
            m_rc2D.X = (float)(pFlip3D->m_workArea.Width - (double)(m_rc2D.Width + m_rc2D.X)
                               + pFlip3D->m_workArea.X * 2.0);
        D2DVector2 *pPos = (D2DVector2 *)&m_rc2D.X;
        *pPos += offset;
        m_rc2D.Width *= scale.x;
        m_size.y *= scale.y;
        m_size.x *= scale.x;
        m_rc2D.X *= scale.x;
        m_rc2D.Y *= scale.y;
        m_rc2D.Height *= scale.y;
    }
    pFlip3D->SetDirtyFlags(FLIP3D_DIRTY_MODELS);
}

// 0x7FF72FD59AC Flip3DWindow::UpdateAlpha
// With more windows than fit, the one at the back of the visible set is half transparent (and fades while a
// rotation moves it in or out); entering and leaving the view fade minimized windows and the desktop; the two
// windows of a rotation step cross-fade.
HRESULT Flip3DWindow::UpdateAlpha(const CFlip3D *pFlip3D, int index)
{
    double rotateFade = 1.0;
    double backFade = 1.0;
    double viewFade = 1.0;
    double rotation = 1.0;
    double progress = 1.0;
    bool fRotating = false;
    if (pFlip3D->m_pRotateTimeline && !pFlip3D->m_pRotateTimeline->IsFinished())
    {
        fRotating = true;
        rotation = pFlip3D->m_pRotateTimeline->GetCurrentValue();
    }
    if (pFlip3D->m_pEnterExitTimeline && !pFlip3D->m_pEnterExitTimeline->IsFinished())
        progress = pFlip3D->m_pEnterExitTimeline->GetCurrentValue();

    if (!pFlip3D->AreAllQualifiedWindowsVisible())
    {
        int cMax = (int)pFlip3D->m_cMaxVisible;
        bool fHalf = true;
        if (fRotating)
        {
            if (pFlip3D->m_flags & FLIP3D_ROTATE_BACKWARD)
            {
                if (m_depth > 1 - cMax)
                {
                    fHalf = false;
                    if (m_depth == 2 - cMax)
                        backFade = rotation * 0.5 + 0.5;
                }
            }
            else if (m_depth > -cMax)
            {
                fHalf = false;
                if (m_depth == 1 - cMax)
                    backFade = (1.0 - rotation) * 0.5 + 0.5;
            }
        }
        else if (index > 1 - cMax)
        {
            fHalf = false;
        }
        if (fHalf)
            backFade = 0.5;
    }

    if (fabsf((float)progress - 1.0f) >= c_flTimelineEpsilon)
    {
        if (fabsf((float)backFade - 1.0f) >= c_flTimelineEpsilon)
            backFade = progress * backFade + 1.0 - progress;
        if (m_pWindowData->IsMinimized())
            viewFade = progress * progress;
        else if (m_pWindowData->m_hwnd == Desk()->m_pWindowList->m_hwndShell)
            viewFade = progress;
    }
    if ((pFlip3D->m_flags & FLIP3D_ROTATING) && this == pFlip3D->m_pFlipIncoming)
    {
        double r = rotation >= 0.5 ? 0.5 : rotation;
        rotateFade = 1.0 - r * 2.0;
    }
    else if (!(pFlip3D->m_flags & FLIP3D_ROTATING) && this == pFlip3D->m_pFlipOutgoing)
    {
        rotateFade = (rotation - 0.5) * 2.0;
    }

    HRESULT hr = S_OK;
    if (m_pSWR)
    {
        hr = m_pSWR->SetOpacity(rotateFade * backFade * viewFade);
        if (FAILED(hr))
            MilTrace(hr, 0xCF6);
    }
    return hr;
}

// 0x7FF72FD5C44 Flip3DWindow::UpdateTransform
// The unit quad scaled to the extent and moved to the position (mirrored in x first for RTL).
HRESULT Flip3DWindow::UpdateTransform()
{
    D2DMatrix mirror, scaling, translation;
    D2DMatrixIdentity(&mirror);
    if (m_fMirrored)
    {
        mirror.m[12] = CLivePreview::ms_opacityGlassSheet;
        mirror.m[0] = -1.0f;
    }
    D2DMatrixScaling(&scaling, m_extent.x, m_extent.y, 1.0f);
    D2DMatrixTranslation(&translation, m_pos.x, m_pos.y, m_pos.z);
    D2DMatrixMultiply(&scaling, &mirror, &scaling);
    D2DMatrixMultiply(&mirror, &scaling, &translation);
    return m_pSWR->SetTransform3D(mirror);
}

// 0x7FF72FD5D10 Flip3DWindow::OnSWRInvalidated
void Flip3DWindow::OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR)
{
    UNREFERENCED_PARAMETER(pSWR);
    Desk()->m_pFlip3D->SetDirtyFlags(FLIP3D_DIRTY_SWR);
}

// 0x7FF72FD5D30 Flip3DWindow::OnSizeChanged
void Flip3DWindow::OnSizeChanged(const CSecondaryWindowRepresentation *pSWR)
{
    OnOriginalRectUpdated(Desk()->m_pFlip3D, pSWR);
}
