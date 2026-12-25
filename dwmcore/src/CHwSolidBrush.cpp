// docs/CHwSolidBrush.md

#include "CHwSolidBrush.h"
#include "Instrumentation.h"

// 0x7FF4E104560 CHwSolidBrush::CHwSolidBrush
CHwSolidBrush::CHwSolidBrush(CD3DDeviceLevel1 *pDevice) : CHwBrush(pDevice), CHwConstantMilColorFColorSource(pDevice)
{
}

// 0x7FF4E0EC900 CHwSolidBrush::SetColor
void CHwSolidBrush::SetColor(const D3DCOLORVALUE &color)
{
    m_color = color;
}

// 0x7FF4E0EBFF0 CHwSolidBrush::SendOperations
HRESULT CHwSolidBrush::SendOperations(CHwPipelineBuilder *pBuilder)
{
    HRESULT hr = pBuilder->Set_Constant(static_cast<CHwConstantColorSource *>(this));
    if (FAILED(hr))
        DoStackCapture(hr, 72);
    return hr;
}
