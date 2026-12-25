// docs/CHwColorTransformColorSource.md

#include "CHwColorTransformColorSource.h"
#include "CHwPipelineShader.h"
#include "Instrumentation.h"
#include "MilMath.h"

// 0x7FF4E15D1C0 CHwColorTransformColorSource::CHwColorTransformColorSource
// The handles and the matrix are left as allocated (ResetForPipelineReuse and SetContext set them before use).
CHwColorTransformColorSource::CHwColorTransformColorSource()
{
}

// 0x7FF4E15D218 CHwColorTransformColorSource::~CHwColorTransformColorSource
CHwColorTransformColorSource::~CHwColorTransformColorSource()
{
}

// 0x7FF4E15D230 CHwColorTransformColorSource::Create
HRESULT CHwColorTransformColorSource::Create(CHwColorTransformColorSource **ppSource)
{
    HRESULT hr = S_OK;
    *ppSource = HeapNew<CHwColorTransformColorSource>();
    if (*ppSource)
    {
        (*ppSource)->AddRef();
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 77);
    }
    return hr;
}

// 0x7FF4E15D298 CHwColorTransformColorSource::SetContext
void CHwColorTransformColorSource::SetContext(const MilColorTransform &transform)
{
    for (int row = 0; row < 4; row++)
        memcpy(&m_matColor.m[4 * row], transform.m[row], 4 * sizeof(float));
    memcpy(m_rgOffset, transform.m[4], sizeof(m_rgOffset));
}

// 0x7FF4E15D2D0 CHwColorTransformColorSource::SetTransformHandles
void CHwColorTransformColorSource::SetTransformHandles(UINT hMatrix, UINT hOffset)
{
    m_hMatrix = hMatrix;
    m_hOffset = hOffset;
}

// 0x7FF4E15D2E0 CHwColorTransformColorSource::GetSourceType
TMILFlagsEnum<CHwColorSource::TypeFlagsEnum> CHwColorTransformColorSource::GetSourceType() const
{
    return ColorTransform;
}

// 0x7FF4E15D2F0 CHwColorTransformColorSource::IsOpaque
// Opaque when no colour channel lowers the alpha and the alpha column keeps it at 1 or more.
bool CHwColorTransformColorSource::IsOpaque() const
{
    return m_matColor.m[3] >= 0.0f && m_matColor.m[7] >= 0.0f && m_matColor.m[11] >= 0.0f &&
           m_matColor.m[15] + m_rgOffset[3] >= 1.0f;
}

// 0x7FF4E15D334 CHwColorTransformColorSource::AlphaScale
void CHwColorTransformColorSource::AlphaScale(float alpha)
{
    m_matColor.m[3] = alpha * m_matColor.m[3];
    m_matColor.m[7] = alpha * m_matColor.m[7];
    m_matColor.m[11] = alpha * m_matColor.m[11];
    m_matColor.m[15] = alpha * m_matColor.m[15];
    m_rgOffset[3] = alpha * m_rgOffset[3];
}

// 0x7FF4E15D37C CHwColorTransformColorSource::SendShaderData
HRESULT CHwColorTransformColorSource::SendShaderData(CHwPipelineShader *pShader, CHwSurfaceRenderTarget *pTarget)
{
    UNREFERENCED_PARAMETER(pTarget);
    if (m_hMatrix != 0xFFFFFFFF && m_hOffset != 0xFFFFFFFF)
    {
        D2DMatrix matTransposed;
        D2DMatrixTranspose(&matTransposed, &m_matColor);
        pShader->SetMatrix4x4(m_hMatrix, &matTransposed);
        pShader->SetFloat4(m_hOffset, m_rgOffset);
    }
    return S_OK;
}

// 0x7FF4E15D3DC CHwColorTransformColorSource::ResetForPipelineReuse
void CHwColorTransformColorSource::ResetForPipelineReuse()
{
    m_hMatrix = 0xFFFFFFFF;
    m_hOffset = 0xFFFFFFFF;
}
