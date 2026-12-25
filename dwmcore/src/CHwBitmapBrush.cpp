// docs/CHwBitmapBrush.md

#include "CHwBitmapBrush.h"
#include "CHwBitmapColorSource.h"
#include "CMILBrushBitmap.h"
#include "Instrumentation.h"

// 0x7FF4E104E90 CHwBitmapBrush::CHwBitmapBrush
CHwBitmapBrush::CHwBitmapBrush(CD3DDeviceLevel1 *pDevice) : CHwBrush(pDevice), m_pTexturedColorSource(nullptr)
{
}

// 0x7FF4E1186B8 CHwBitmapBrush::~CHwBitmapBrush
CHwBitmapBrush::~CHwBitmapBrush()
{
}

// 0x7FF4E0BB97C CHwBitmapBrush::Release
ULONG CHwBitmapBrush::Release()
{
    if (m_pTexturedColorSource)
    {
        m_pTexturedColorSource->Release();
        m_pTexturedColorSource = nullptr;
    }
    return 0;
}

// 0x7FF4E0BB9A8 CHwBitmapBrush::SendOperations
HRESULT CHwBitmapBrush::SendOperations(CHwPipelineBuilder *pBuilder)
{
    HRESULT hr = pBuilder->Set_Texture(m_pTexturedColorSource);
    if (FAILED(hr))
        DoStackCapture(hr, 162);
    return hr;
}

// 0x7FF4E0BF7E8 CHwBitmapBrush::SetBrushAndContext
HRESULT CHwBitmapBrush::SetBrushAndContext(CMILBrush *pBrush, const CHwBrushContext &context)
{
    HRESULT hr = CHwBitmapColorSource::DeriveFromBrushAndContext(
        m_pDevice, pBrush ? static_cast<CMILBrushBitmap *>(pBrush) : nullptr, context, &m_pTexturedColorSource);
    if (FAILED(hr))
        DoStackCapture(hr, 133);
    return hr;
}
