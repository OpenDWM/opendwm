// docs/CMILBitmapSourceFromWic.md

#include "CMILBitmapSourceFromWic.h"
#include "Instrumentation.h"

// 0x7FF4E164A30 CMILBitmapSourceFromWic::CMILBitmapSourceFromWic
CMILBitmapSourceFromWic::CMILBitmapSourceFromWic(IWICBitmapSource *pSource)
{
    m_pSource = pSource;
    pSource->AddRef();
}

// 0x7FF4E164AF0 CMILBitmapSourceFromWic::~CMILBitmapSourceFromWic
// 0x7FF4E164FC8 [thunk]:CMILBitmapSourceFromWic::`vector deleting destructor'`adjustor{16}'
CMILBitmapSourceFromWic::~CMILBitmapSourceFromWic()
{
    if (m_pSource)
        m_pSource->Release();
}

// 0x7FF4E164B58 CMILBitmapSourceFromWic::HrFindInterface
// E_NOINTERFACE (not E_INVALIDARG) for a NULL ppv.
HRESULT CMILBitmapSourceFromWic::HrFindInterface(REFIID riid, void **ppv)
{
    if (ppv)
    {
        if (riid == IID_IMILBitmapSource)
        {
            *ppv = static_cast<IMILBitmapSource *>(this);
            return S_OK;
        }
        if (riid == IID_IWICBitmapSource)
        {
            *ppv = static_cast<IWICBitmapSource *>(this);
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}

// 0x7FF4E14B340 CMILBitmapSourceFromWic::GetCBitmapNoRef
HRESULT CMILBitmapSourceFromWic::GetCBitmapNoRef(CBitmap **ppBitmap)
{
    UNREFERENCED_PARAMETER(ppBitmap);
    return E_NOINTERFACE;
}

// 0x7FF4E164DA0 CMILBitmapSourceFromWic::GetSize
// 0x7FF4E164F98 [thunk]:CMILBitmapSourceFromWic::GetSize`adjustor{8}'
HRESULT CMILBitmapSourceFromWic::GetSize(UINT *puiWidth, UINT *puiHeight)
{
    Enter();
    HRESULT hr = m_pSource->GetSize(puiWidth, puiHeight);
    Leave();
    return hr;
}

// 0x7FF4E164E78 CMILBitmapSourceFromWic::GetPixelFormat
HRESULT CMILBitmapSourceFromWic::GetPixelFormat(MilPixelFormat::Enum *pFormat)
{
    Enter();
    GUID guid;
    HRESULT hr = static_cast<IWICBitmapSource *>(this)->GetPixelFormat(&guid);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 119);
    }
    else
    {
        hr = HrWicPfToMil(guid, pFormat);
        if (FAILED(hr))
            DoStackCapture(hr, 120);
    }
    Leave();
    return hr;
}

// 0x7FF4E164E14 CMILBitmapSourceFromWic::GetPixelFormat
HRESULT CMILBitmapSourceFromWic::GetPixelFormat(WICPixelFormatGUID *pFormat)
{
    Enter();
    HRESULT hr = m_pSource->GetPixelFormat(pFormat);
    Leave();
    return hr;
}

// 0x7FF4E164F24 CMILBitmapSourceFromWic::GetResolution
// 0x7FF4E164FB8 [thunk]:CMILBitmapSourceFromWic::GetResolution`adjustor{8}'
HRESULT CMILBitmapSourceFromWic::GetResolution(double *pDpiX, double *pDpiY)
{
    Enter();
    HRESULT hr = m_pSource->GetResolution(pDpiX, pDpiY);
    Leave();
    return hr;
}

// 0x7FF4E164CDC CMILBitmapSourceFromWic::CopyPalette
HRESULT CMILBitmapSourceFromWic::CopyPalette(IMILPalette *pPalette)
{
    HRESULT hr;
    IWICPalette *pWicPalette = nullptr;
    Enter();
    if (!pPalette)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 84);
    }
    else
    {
        hr = pPalette->QueryInterface(IID_IWICPalette, (void **)&pWicPalette);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 86);
        }
        else
        {
            hr = m_pSource->CopyPalette(pWicPalette);
            if (FAILED(hr))
                DoStackCapture(hr, 87);
        }
    }
    if (pWicPalette)
    {
        pWicPalette->Release();
        pWicPalette = nullptr;
    }
    Leave();
    return hr;
}

// 0x7FF4E164C78 CMILBitmapSourceFromWic::CopyPalette
HRESULT CMILBitmapSourceFromWic::CopyPalette(IWICPalette *pPalette)
{
    Enter();
    HRESULT hr = m_pSource->CopyPalette(pPalette);
    Leave();
    return hr;
}

// 0x7FF4E164BE8 CMILBitmapSourceFromWic::CopyPixels
// 0x7FF4E164FA8 [thunk]:CMILBitmapSourceFromWic::CopyPixels`adjustor{8}'
HRESULT CMILBitmapSourceFromWic::CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer)
{
    Enter();
    HRESULT hr = m_pSource->CopyPixels(prc, cbStride, cbBufferSize, pbBuffer);
    Leave();
    return hr;
}
