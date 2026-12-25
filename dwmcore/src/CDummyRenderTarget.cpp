// docs/CDummyRenderTarget.md

#include "CDummyRenderTarget.h"
#include "Instrumentation.h"

CDummyRenderTarget g_DummyRenderTarget;

// 0x7FF4E10B4C4 CDummyRenderTarget::CDummyRenderTarget
CDummyRenderTarget::CDummyRenderTarget()
{
    m_matDeviceTransform.SetToIdentity();
    m_matDeviceTransform.m[0] = 96.0f;
    m_matDeviceTransform.m[5] = 96.0f;
}

// 0x7FF4E160874 CDummyRenderTarget::QueryInterface
HRESULT CDummyRenderTarget::QueryInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_IMILRenderTarget || riid == IID_IMILRenderTargetHWND)
        *ppv = static_cast<IMILRenderTargetHWND *>(this);
    else if (riid == IID_IRenderTargetInternal)
        *ppv = static_cast<IRenderTargetInternal *>(this);
    else if (riid == IID_IMILRenderTargetBitmap)
        *ppv = static_cast<IMILRenderTargetBitmap *>(this);
    else if (riid == IID_IMILBitmapSource)
        *ppv = static_cast<IMILBitmapSource *>(this);
    else
        return E_NOINTERFACE;
    return S_OK;
}

// 0x7FF4E1609E0 CDummyRenderTarget::GetBounds
void CDummyRenderTarget::GetBounds(MilRectF *prcBounds)
{
    prcBounds->left = 0;
    prcBounds->top = 0;
    prcBounds->right = 0;
    prcBounds->bottom = 0;
}

// 0x7FF4E160A00 CDummyRenderTarget::CreateRenderTargetBitmap
HRESULT CDummyRenderTarget::CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags,
                                                     DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace,
                                                     void **ppSharedHandle, IMILRenderTargetBitmap **ppBitmap)
{
    UNREFERENCED_PARAMETER(uWidth);
    UNREFERENCED_PARAMETER(uHeight);
    UNREFERENCED_PARAMETER(usage);
    UNREFERENCED_PARAMETER(dwFlags);
    UNREFERENCED_PARAMETER(pFormat);
    UNREFERENCED_PARAMETER(fAlpha);
    UNREFERENCED_PARAMETER(colorSpace);
    UNREFERENCED_PARAMETER(ppSharedHandle);
    *ppBitmap = AsBitmap();
    return S_OK;
}

// 0x7FF4E160A24 CDummyRenderTarget::GetBits
HRESULT CDummyRenderTarget::GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y)
{
    UNREFERENCED_PARAMETER(prc);
    UNREFERENCED_PARAMETER(pBitmap);
    UNREFERENCED_PARAMETER(x);
    UNREFERENCED_PARAMETER(y);
    DoStackCapture(E_NOTIMPL, 532);
    return E_NOTIMPL;
}

// 0x7FF4E160A54 CDummyRenderTarget::GetBitmapSource
HRESULT CDummyRenderTarget::GetBitmapSource(IMILBitmapSource **ppBitmap)
{
    *ppBitmap = static_cast<IMILBitmapSource *>(this);
    return S_OK;
}

// 0x7FF4E160A84 CDummyRenderTarget::GetSize
HRESULT CDummyRenderTarget::GetSize(UINT *puiWidth, UINT *puiHeight)
{
    *puiWidth = 1;
    *puiHeight = 1;
    return S_OK;
}

// 0x7FF4E160A98 CDummyRenderTarget::GetInvalidRegions
HRESULT CDummyRenderTarget::GetInvalidRegions(const MilRectF **pprcInvalid, UINT *pcRects)
{
    *pprcInvalid = nullptr;
    *pcRects = 0;
    return S_OK;
}

// 0x7FF4E160AAC CDummyRenderTarget::GetIntersectionWithDisplay
void CDummyRenderTarget::GetIntersectionWithDisplay(UINT uDisplay, RECT *prc)
{
    UNREFERENCED_PARAMETER(uDisplay);
    prc->left = 0;
    prc->top = 0;
    prc->right = 0;
    prc->bottom = 0;
}

// Defined inline in the header:
// 0x7FF4E1609F4 CDummyRenderTarget::GetDeviceTransform
// 0x7FF4E160A48 CDummyRenderTarget::GetType
// 0x7FF4E160A74 CDummyRenderTarget::GetCacheableBitmapSource
// 0x7FF4E160AC0 CDummyRenderTarget::WaitForVBlank
// 0x7FF4E160ACC CDummyRenderTarget::GetPresentStatistics
