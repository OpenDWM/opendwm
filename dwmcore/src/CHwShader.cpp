// docs/CHwShader.md

#include "CHwShader.h"
#include "CD3DDeviceLevel1.h"
#include "CFillTessellator.h"
#include "CHw3DGeometryRenderer.h"
#include "CHwRenderStateManager.h"
#include "CHwShaderPipeline.h"
#include "CMILMesh3D.h"
#include "CShapeBase.h"
#include "Instrumentation.h"

// 0x7FF4E0EFB30 CHwShader::CHwShader
CHwShader::CHwShader(CD3DDeviceLevel1 *pDevice) : m_pDevice(pDevice), m_cPasses(0), m_rgPasses(m_rgPassesInline, 1)
{
}

// 0x7FF4E0CBA70 CHwShader::GetNumPasses
UINT CHwShader::GetNumPasses()
{
    return m_cPasses;
}

// 0x7FF4E0CB8AC CHwShader::DrawHwVertexBuffer
// Builds a vertex buffer from the geometry with the shader's builder, then draws it once per pass. End runs whenever
// Begin succeeded; its result is returned when everything else succeeded.
HRESULT CHwShader::DrawHwVertexBuffer(CD3DDeviceLevel1 *pDevice, CHwSurfaceRenderTarget *pRenderTarget,
                                      IGeometryGenerator *pGeometryGenerator, CBufferDispenser *pBufferDispenser,
                                      const CMilRectL &rcRenderBounds, int mvfIn, bool fZBufferEnabled)
{
    HRESULT hr;
    CHwVertexBuffer::Builder *pBuilder = nullptr;
    CHwVertexBuffer *pVertexBuffer = nullptr;
    ULONG mvf = (ULONG)mvfIn;

    pDevice->GetRenderStateManager()->Set2DTransformForVertexShader(0);

    hr = Begin(pRenderTarget, rcRenderBounds, fZBufferEnabled);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 194);
        goto Cleanup;
    }

    {
        HRESULT hrEnd;
        UINT uLine = 0;
        pGeometryGenerator->GetPerVertexDataType(mvf);
        hr = CreateCompatibleVertexBufferBuilder(mvf, MILVFAttrDiffuse, pBufferDispenser, &pBuilder);
        if (FAILED(hr))
        {
            uLine = 206;
            goto Failed;
        }
        hr = pBuilder->FinalizeMappings();
        if (FAILED(hr))
        {
            uLine = 210;
            goto Failed;
        }
        hr = pBuilder->BeginBuilding();
        if (FAILED(hr))
        {
            uLine = 212;
            goto Failed;
        }
        hr = pGeometryGenerator->SendGeometry(pBuilder);
        if (FAILED(hr))
        {
            uLine = 214;
            goto Failed;
        }
        if (hr != S_NOTHING_TO_FILL)
        {
            hr = pBuilder->EndBuilding(&pVertexBuffer);
            if (FAILED(hr))
            {
                uLine = 223;
                goto Failed;
            }
            pVertexBuffer->SendVertexFormat(pDevice);

            UINT cPasses = GetNumPasses();
            for (UINT uPass = 0; uPass < cPasses; uPass++)
            {
                VertexType::Enum vertexType = (VertexType::Enum)pBuilder->GetVertexType();
                hr = SetupPassVirtual(nullptr, nullptr, &vertexType, uPass);
                if (FAILED(hr))
                {
                    uLine = 239;
                    goto Failed;
                }
                hr = pVertexBuffer->DrawPrimitive(m_pDevice);
                if (FAILED(hr))
                {
                    uLine = 241;
                    goto Failed;
                }
            }
        }
        goto EndPasses;

    Failed:
        DoStackCapture(hr, uLine);

    EndPasses:
        hrEnd = End();
        if (SUCCEEDED(hr))
            hr = hrEnd;
    }

Cleanup:
    if (pBuilder)
        delete pBuilder;
    return hr;
}

// 0x7FF4E0EA868 CHwShader::DrawMesh3D
HRESULT CHwShader::DrawMesh3D(CD3DDeviceLevel1 *pDevice, CHwSurfaceRenderTarget *pRenderTarget, CMILMesh3D *pMesh,
                              const CMilRectL &rcRenderBounds, CContextState *pContextState, bool fZBufferEnabled)
{
    HRESULT hr = Begin(pRenderTarget, rcRenderBounds, fZBufferEnabled);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 72);
        return hr;
    }
    hr = ShaderDrawMesh3D(pDevice, pRenderTarget, pMesh, pContextState);
    if (FAILED(hr))
        DoStackCapture(hr, 87);
    HRESULT hrEnd = End();
    if (SUCCEEDED(hr))
        hr = hrEnd;
    return hr;
}

// 0x7FF4E0EA900 CHwShader::ShaderDrawMesh3D
// Each pass: a 3-D shader pipeline (no vertex builder) set up by the pass, executed, then the mesh rendered by a
// CHw3DGeometryRenderer straight into the device's dynamic buffers. The context state is not used.
HRESULT CHwShader::ShaderDrawMesh3D(CD3DDeviceLevel1 *pDevice, CHwSurfaceRenderTarget *pRenderTarget,
                                    const CMILMesh3D *pMesh, CContextState *)
{
    HRESULT hr = S_OK;
    CHwShaderPipeline pipeline(pRenderTarget, false);

    UINT cPasses = GetNumPasses();
    if (cPasses)
    {
        VertexType::Enum vertexTypeInitial = CHw3DGeometryRenderer::GetVertexType();
        for (UINT uPass = 0; uPass < cPasses; uPass++)
        {
            CHw3DGeometryRenderer renderer(pDevice, const_cast<CMILMesh3D *>(pMesh)->HasBlendColors());
            VertexType::Enum vertexType = vertexTypeInitial;
            hr = SetupPassVirtual(&renderer, &pipeline, &vertexType, uPass);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 135);
                break;
            }
            hr = pipeline.Execute();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 141);
                break;
            }
            DWORD dwDiffuse = 0;
            hr = renderer.Render(pMesh, dwDiffuse, pDevice);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 145);
                break;
            }
            pipeline.ReleaseExpensiveResources();
        }
    }
    pipeline.ReleaseExpensiveResources();
    return hr;
}
