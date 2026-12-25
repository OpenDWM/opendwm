#include "CFullScreenMagnifier.h"
#include "CResource.h"
#include "Globals.h"
#include "platform/MitHitTest.h"

// MILCMD_TARGET_SETCLEARCOLOR (70)
struct MILCMD_TARGET_SETCLEARCOLOR
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilColorF clearColor;           // +0x08
};
static_assert(sizeof(MILCMD_TARGET_SETCLEARCOLOR) == 0x18, "MILCMD_TARGET_SETCLEARCOLOR");

// 0x7FF72FB5DE0 CFullScreenMagnifier::SetRenderTarget
HRESULT CFullScreenMagnifier::SetRenderTarget(CResource *pRenderTarget)
{
    ReplaceInterface(m_pRenderTarget, pRenderTarget);
    return S_OK;
}

// 0x7FF72FB6988 CFullScreenMagnifier::CFullScreenMagnifier
CFullScreenMagnifier::CFullScreenMagnifier(MIL_CHANNEL__ *pChannel, CResource *pRenderTarget, CVisual *pDesktopVisual)
    : m_pChannel(pChannel), m_factor(1.0), m_offsetX(0.0), m_offsetY(0.0), m_colorEffect(gMilColorTransfIdentity),
      m_colorFilter(gMilColorTransfIdentity)
{
    ReplaceInterface(m_pRenderTarget, pRenderTarget);
    ReplaceInterface(m_pDesktopVisual, pDesktopVisual);
}

// 0x7FF72FB95F0 CFullScreenMagnifier::Create
HRESULT CFullScreenMagnifier::Create(MIL_CHANNEL__ *pChannel, CResource *pRenderTarget, CVisual *pDesktopVisual,
                                     CFullScreenMagnifier **ppMagnifier)
{
    CFullScreenMagnifier *pMagnifier = HeapNew<CFullScreenMagnifier>(pChannel, pRenderTarget, pDesktopVisual);
    if (!pMagnifier)
    {
        MilTrace(E_OUTOFMEMORY, 0x5D);
        return E_OUTOFMEMORY;
    }
    HRESULT hr = pMagnifier->Initialize();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x5F);
    }
    else
    {
        *ppMagnifier = pMagnifier;
        pMagnifier->AddRef();
    }
    pMagnifier->Release();
    return hr;
}

// 0x7FF72FB968C CFullScreenMagnifier::Initialize
// The result of UpdateSettings is ignored.
HRESULT CFullScreenMagnifier::Initialize()
{
    UpdateSettings(1.0, 0.0, 0.0);
    return S_OK;
}

// 0x7FF72FB96B4 CFullScreenMagnifier::UpdateSettings
// Above a factor of 1.01 the desktop is scaled around the given offset (truncated to pixels), and the render
// target clears to opaque black where the scaled desktop no longer reaches.
HRESULT CFullScreenMagnifier::UpdateSettings(double factor, double dx, double dy)
{
    bool fChanged = m_factor != factor;
    m_factor = factor;
    m_offsetX = dx;
    m_offsetY = dy;
    MitHitTest::SetMagnification(factor, dx, dy);   // PORT10: win32k's hit tests are magnified (build 15063+)
    double scale;
    if (factor > 1.01)
    {
        if (fChanged && m_pRenderTarget)
        {
            MILCMD_TARGET_SETCLEARCOLOR cmd = {};
            cmd.Type = MilCmdTargetSetClearColor;
            cmd.clearColor.a = 1.0f;
            HRESULT hr = m_pRenderTarget->Send(&cmd, sizeof(cmd));
            if (FAILED(hr))
            {
                MilTrace(hr, 0xAC);
                return hr;
            }
        }
        m_pDesktopVisual->SetInterpolationMode(1);
        POINT pt = { (int)m_offsetX, (int)m_offsetY };
        m_pDesktopVisual->SetOffset(&pt);
        scale = m_factor;
    }
    else
    {
        m_pDesktopVisual->SetInterpolationMode(0);
        m_pDesktopVisual->ClearInterpolationMode();
        POINT pt = { 0, 0 };
        m_pDesktopVisual->SetOffset(&pt);
        scale = 1.0;
    }
    m_pDesktopVisual->SetScale(scale, scale);
    HRESULT hr = m_pDesktopVisual->RenderRecursive();
    if (FAILED(hr))
        MilTrace(hr, 0xDB);
    return hr;
}

// 0x7FF72FC0630 CFullScreenMagnifier::~CFullScreenMagnifier
CFullScreenMagnifier::~CFullScreenMagnifier()
{
    ReleaseInterface(m_pDesktopVisual);
    ReleaseInterface(m_pRenderTarget);
    m_pChannel = nullptr;
}

// 0x7FF72FD6B48 CFullScreenMagnifier::OnSetDesktopColorEffect
HRESULT CFullScreenMagnifier::OnSetDesktopColorEffect(const MilColorTransform &transform)
{
    m_colorEffect = transform;
    return UpdateColorTransform();
}

// PORT10: not in the original (19041 udwm 0x180088114 CFullScreenMagnifier::OnSetPersistentDesktopColorEffect). Windows
// 10's colour filter, which stays whatever the magnifier does.
HRESULT CFullScreenMagnifier::OnSetDesktopColorFilter(const MilColorTransform &transform)
{
    m_colorFilter = transform;
    return UpdateColorTransform();
}

// PORT10: not in the original (19041 udwm 0x180088198 CFullScreenMagnifier::UpdateColorTransform). A colour is a row
// vector: the filter first, then the magnifier's effect. Without a filter the visual gets the effect, as on Windows 7.
HRESULT CFullScreenMagnifier::UpdateColorTransform()
{
    MilColorTransform transform = {};
    for (UINT row = 0; row < 5; ++row)
    {
        for (UINT column = 0; column < 5; ++column)
        {
            for (UINT i = 0; i < 5; ++i)
                transform.m[row * 5 + column] += m_colorFilter.m[row * 5 + i] * m_colorEffect.m[i * 5 + column];
        }
    }
    HRESULT hr = m_pDesktopVisual->SetColorTransform(transform);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xF3);
        return hr;
    }
    hr = m_pDesktopVisual->RenderRecursive();
    if (FAILED(hr))
        MilTrace(hr, 0xF8);
    return hr;
}

// 0x7FF72FD6BA8 CFullScreenMagnifier::OnSetDesktopMagnificationFactor
HRESULT CFullScreenMagnifier::OnSetDesktopMagnificationFactor(double factor, int dx, int dy)
{
    HRESULT hr = UpdateSettings(factor, (double)dx, (double)dy);
    if (FAILED(hr))
        MilTrace(hr, 0x114);
    return hr;
}
