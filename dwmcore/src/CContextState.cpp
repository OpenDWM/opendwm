// docs/CContextState.md

#include "CContextState.h"
#include "CDisplaySet.h"
#include "CMILMesh3D.h"
#include "CMilPointAndSize3F.h"
#include "Instrumentation.h"
#include "MilMath.h"

// 0x7FF4E0C8DFC CContextState::CContextState
// With fSkipMatrices the 3-D matrices and the two values at +0x144 are left to the caller.
CContextState::CContextState(int fSkipMatrices)
{
    m_aliasedClip.m_fUnclipped = TRUE;
    CMILLightAmbient ambient;
    memcpy(m_lightData.m_reserved58, &ambient, sizeof(void *));
    new (m_lightData.m_reserved70) DynArrayImpl<0>(nullptr, 0);
    new (m_lightData.m_reserved90) DynArrayImpl<0>(nullptr, 0);
    m_lightData.Reset(false);
    m_pRenderOptions = nullptr;
    m_fUsesWorldSpace = false;
    m_f3D = false;
    m_fWindowBackdrop = false;      // OpenDWM
    memcpy(&m_worldMatrix, &IdentityMatrix, sizeof(m_worldMatrix));
    m_worldToDevice.SetToIdentity();
    if (!fSkipMatrices)
    {
        D2DMatrixIdentity(&m_mat3DWorld);
        D2DMatrixIdentity(&m_mat3DView);
        D2DMatrixIdentity(&m_mat3DProjection);
        m_mat3DHomogeneousToDevice.SetToIdentity();
        m_cullMode = 1;
        m_u144 = 4;
    }
    m_u1A8 = 0;
    m_p278 = nullptr;
    m_pDisplaySettings = &CDisplaySet::sc_hardCodedDisplaySettings;
}

// (Inlined in the callers: the two arrays of the light data.)
CContextState::~CContextState()
{
    reinterpret_cast<DynArrayImpl<0> *>(m_lightData.m_reserved90)->~DynArrayImpl();
    reinterpret_cast<DynArrayImpl<0> *>(m_lightData.m_reserved70)->~DynArrayImpl();
}

// 0x7FF4E0E7BB0 CombineContextState3DTransforms
void CombineContextState3DTransforms(const CContextState *pContextState,
                                     CMultiOutSpaceMatrix<CoordinateSpace::Local3D> *pMatrix)
{
    pMatrix->SetToMultiplyResult(*static_cast<const CBaseMatrix *>(&pContextState->m_mat3DWorld),
                                 *static_cast<const CBaseMatrix *>(&pContextState->m_mat3DView));
    pMatrix->Multiply(*static_cast<const CBaseMatrix *>(&pContextState->m_mat3DProjection));
    pMatrix->Multiply(pContextState->m_mat3DHomogeneousToDevice);
}

// 0x7FF4E0EB280 ApplyProjectedMeshTo2DState
HRESULT ApplyProjectedMeshTo2DState(const CContextState *pContextState, CMILMesh3D *pMesh, const CMILSurfaceRect &rcClip,
                                    CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> *pmatTextureToIdeal,
                                    CMILSurfaceRect *prcBounds, bool *pfVisible,
                                    CRectF<CoordinateSpace::BaseSampling> *prcTexture, D2DVector2 *pvecDDXY)
{
    CMultiOutSpaceMatrix<CoordinateSpace::Local3D> matLocalToDevice;
    CMilPointAndSize3F boxBounds;
    CMultiSpaceRectF<CoordinateSpace::PageInPixels, CoordinateSpace::DeviceHPC> rcDevice;
    CMILSurfaceRect rcUnused;

    CombineContextState3DTransforms(pContextState, &matLocalToDevice);
    HRESULT hr = pMesh->GetBounds(&boxBounds);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 487);
        return hr;
    }
    hr = pMesh->GetTextureCoordinateBounds(prcTexture);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 492);
        return hr;
    }
    Calc2DBoundsAndIdealSamplingEstimates(matLocalToDevice, &boxBounds, prcTexture, pmatTextureToIdeal, &rcDevice, pvecDDXY);
    *pfVisible = IntersectBoundsRectFWithSurfaceRect(*reinterpret_cast<const CRectF<CoordinateSpace::DeviceHPC> *>(&rcDevice),
                                                     rcClip, prcBounds ? prcBounds : &rcUnused);
    return hr;
}
