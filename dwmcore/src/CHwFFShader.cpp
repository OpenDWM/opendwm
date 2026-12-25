// docs/CHwFFShader.md

#include "CHwFFShader.h"
#include "CHwBrush.h"
#include "IMILEffectList.h"
#include "Instrumentation.h"

// 0x7FF4E0EA014 CHwFFShader::CHwFFShader
CHwFFShader::CHwFFShader(CD3DDeviceLevel1 *pDevice)
    : CHwShader(pDevice), m_pBrush(nullptr), m_pEffects(nullptr), m_pContext(nullptr)
{
    m_cPasses = 1;
}

// 0x7FF4E0EACCC CHwFFShader::~CHwFFShader
CHwFFShader::~CHwFFShader()
{
    if (m_pBrush)
        m_pBrush->Release();
    if (m_pEffects)
        m_pEffects->Release();
}

// 0x7FF4E0EB77C CHwFFShader::Init
// Takes over the brush's reference (it is not AddRef'd here but released by the destructor).
HRESULT CHwFFShader::Init(CHwBrush *pBrush, IMILEffectList *pEffects, const CHwBrushContext &context)
{
    HwShaderPassInfo pass = {1, 1};
    HRESULT hr = AddPass(pass);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 94);
        return hr;
    }
    m_pBrush = pBrush;
    m_pEffects = pEffects;
    if (pEffects)
        pEffects->AddRef();
    m_pContext = &context;
    return hr;
}
