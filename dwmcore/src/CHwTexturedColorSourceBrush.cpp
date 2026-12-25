// docs/CHwTexturedColorSourceBrush.md

#include "CHwTexturedColorSourceBrush.h"
#include "Instrumentation.h"

// 0x7FF4E0CE788 CHwTexturedColorSourceBrush::CHwTexturedColorSourceBrush
CHwTexturedColorSourceBrush::CHwTexturedColorSourceBrush(CD3DDeviceLevel1 *pDevice,
                                                         CHwTexturedColorSource *pTexturedColorSource)
    : CHwBrush(pDevice), m_pTexturedColorSource(pTexturedColorSource)
{
}

// 0x7FF4E0CE850 CHwTexturedColorSourceBrush::~CHwTexturedColorSourceBrush
CHwTexturedColorSourceBrush::~CHwTexturedColorSourceBrush()
{
}

// 0x7FF4E0CE86C CHwTexturedColorSourceBrush::SendOperations
HRESULT CHwTexturedColorSourceBrush::SendOperations(CHwPipelineBuilder *pBuilder)
{
    HRESULT hr = pBuilder->Set_Texture(m_pTexturedColorSource);
    if (FAILED(hr))
        DoStackCapture(hr, 92);
    return hr;
}
