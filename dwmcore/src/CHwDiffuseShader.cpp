// docs/CHwDiffuseShader.md

#include "CHwDiffuseShader.h"
#include "CHwBrush.h"
#include "CHwPipeline.h"
#include "Instrumentation.h"

// 0x7FF4E0EA0C0 CHwDiffuseShader::AddRef
// 0x7FF4E15D0B0 / 0x7FF4E15D0C0 [thunk] CHwDiffuseShader::AddRef / Release`adjustor{64}' (compiler-made)
ULONG CHwDiffuseShader::AddRef()
{
    return CMILRefCountBase::AddRef();
}

// 0x7FF4E0EA0D0 CHwDiffuseShader::Release
ULONG CHwDiffuseShader::Release()
{
    return CMILRefCountBase::Release();
}

// 0x7FF4E0EB6B4 CHwDiffuseShader::Create
HRESULT CHwDiffuseShader::Create(CD3DDeviceLevel1 *pDevice, CHwBrush *pBrush, IMILEffectList *pEffects,
                                 const CHwBrushContext &context, CHwDiffuseShader **ppShader)
{
    HRESULT hr;
    *ppShader = nullptr;
    CHwDiffuseShader *pShader = HeapNew<CHwDiffuseShader>(pDevice);
    if (!pShader)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 180);
        return hr;
    }
    pShader->AddRef();
    hr = pShader->Init(pBrush, pEffects, context);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 190);
        pShader->Release();
    }
    else
    {
        *ppShader = pShader;
    }
    return hr;
}

// 0x7FF4E0EA064 CHwDiffuseShader::SetupPassVirtual
// The brush, its effects and context, source-over, without an outside rectangle.
HRESULT CHwDiffuseShader::SetupPassVirtual(IGeometryGenerator *pGeometryGenerator, CHwPipeline *pPipeline,
                                           VertexType::Enum *pVertexType, UINT)
{
    IHwPrimaryColorSource *pSource = m_pBrush ? static_cast<IHwPrimaryColorSource *>(m_pBrush) : nullptr;
    return pPipeline->InitializeForRendering(MilCompositingMode::SourceOver, pGeometryGenerator, pVertexType, pSource,
                                             m_pEffects, m_pContext, nullptr, true);
}
