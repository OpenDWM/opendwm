// docs/CMilScene3DDuce.md

#include "CMilScene3DDuce.h"
#include "CDrawingContext.h"
#include "CModelWalker.h"
#include "MilMath.h"
#include "CMilModel3DGroupDuce.h"
#include "CMilCameraDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0E688C CMilScene3DDuce::~CMilScene3DDuce
CMilScene3DDuce::~CMilScene3DDuce()
{
    CMilScene3DDuce::UnRegisterNotifiers();
}

// 0x7FF4E0E6094 CMilScene3DDuce::IsOfType
bool CMilScene3DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_SCENE3D;
}

// 0x7FF4E0E60DC CMilScene3DDuce::UnRegisterNotifiers
void CMilScene3DDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pModels);
    UnRegisterNotifier(m_pCamera);
    UnRegisterNotifier(m_pViewportAnimations);
}

// 0x7FF4E0E6354 CMilScene3DDuce::ProcessUpdate
HRESULT CMilScene3DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SCENE3D *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_SCENE3D cmd = *pCmd;

    UnRegisterNotifiers();
    if (cmd.hModels)
    {
        m_pModels = static_cast<CMilModel3DGroupDuce *>(pTable->GetResource(cmd.hModels, TYPE_MODEL3DGROUP));
        if (!m_pModels)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 211);
    }
    else
    {
        m_pModels = nullptr;
    }
    if (cmd.hCamera)
    {
        m_pCamera = static_cast<CMilCameraDuce *>(pTable->GetResource(cmd.hCamera, TYPE_CAMERA));
        if (!m_pCamera)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 231);
    }
    else
    {
        m_pCamera = nullptr;
    }
    m_viewport = cmd.viewport;
    if (cmd.hViewportAnimations)
    {
        m_pViewportAnimations =
            static_cast<CMilSlaveRect *>(pTable->GetResource(cmd.hViewportAnimations, TYPE_RECTRESOURCE));
        if (!m_pViewportAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 251);
    }
    else
    {
        m_pViewportAnimations = nullptr;
    }
    IFC(RegisterNotifiers(pTable), 261);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0E6428 CMilScene3DDuce::RegisterNotifiers
HRESULT CMilScene3DDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pModels), 285);
    IFC(RegisterNotifier(m_pCamera), 286);
    IFC(RegisterNotifier(m_pViewportAnimations), 287);
Cleanup:
    return hr;
}

// 0x7FF4E0E75F8 CMilScene3DDuce::SynchronizeAnimatedFields
HRESULT CMilScene3DDuce::SynchronizeAnimatedFields()
{
    if (m_pViewportAnimations)
        m_viewport = m_pViewportAnimations->m_value;
    return S_OK;
}

// 0x7FF4E0E7668 CMilScene3DDuce::RenderCamera
// Applies the camera to the context state with the viewport size and, when given, the depth span as the clip planes
// (else 0 and 1). *pfSkip: the camera found nothing to render.
HRESULT CMilScene3DDuce::RenderCamera(CContextState *pState, CMilSlaveResource *pCamera, const float *pDepthSpan,
                                      bool *pfSkip)
{
    *pfSkip = false;
    if (!pCamera)
        return TraceHR(E_HANDLE, 152);
    if (!pCamera->IsOfType(TYPE_CAMERA))
        return TraceHR(E_INVALIDARG, 182);

    float flNear = 0.0f;
    float flFar = 1.0f;
    bool fHaveSpan = pDepthSpan != nullptr;
    if (fHaveSpan)
    {
        flNear = pDepthSpan[0];
        flFar = pDepthSpan[1];
    }
    bool fRenderRequired;
    // The result is ignored.
    static_cast<CMilCameraDuce *>(pCamera)->ApplyToContextState(pState, static_cast<float>(m_viewport.Width),
                                                                static_cast<float>(m_viewport.Height), fHaveSpan,
                                                                flNear, flFar, fRenderRequired);
    *pfSkip = !fRenderRequired;
    return S_OK;
}

// 0x7FF4E0E7738 CMilScene3DDuce::IsDepthSpanRequired
HRESULT CMilScene3DDuce::IsDepthSpanRequired(CMilSlaveResource *pCamera, CMILMatrix *pViewTransform, bool *pfRequired)
{
    if (!pCamera)
        return TraceHR(E_HANDLE, 214);
    *pfRequired = false;
    if (!pCamera->IsOfType(TYPE_CAMERA))
        return TraceHR(E_INVALIDARG, 227);

    CMilCameraDuce *pCameraDuce = static_cast<CMilCameraDuce *>(pCamera);
    *pfRequired = pCameraDuce->ShouldComputeClipPlanes();
    // The result is ignored.
    pCameraDuce->GetViewTransform(pViewTransform);
    return S_OK;
}

// 0x7FF4E0E77B0 CMilScene3DDuce::SynchronizeAnimations
// Only checks the camera (the matrix camera has nothing to synchronise).
HRESULT CMilScene3DDuce::SynchronizeAnimations(CMilSlaveResource *pCamera)
{
    if (!pCamera)
        return TraceHR(E_HANDLE, 253);
    if (!pCamera->IsOfType(TYPE_MATRIXCAMERA))
        return TraceHR(E_INVALIDARG, 257);
    return S_OK;
}

// 0x7FF4E0E8BA8 CMilScene3DDuce::RenderScene3D
HRESULT CMilScene3DDuce::RenderScene3D(CDrawingContext *pContext, IRenderTargetInternal *pTarget, CContextState *pState)
{
    HRESULT hr = SynchronizeAnimatedFields();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 47);
    }
    else
    {
        CMilRectF rcViewport;
        rcViewport.left = (float)m_viewport.X;
        rcViewport.top = (float)m_viewport.Y;
        rcViewport.right = (float)(m_viewport.X + m_viewport.Width);
        rcViewport.bottom = (float)(m_viewport.Y + m_viewport.Height);

        const CMilRectF &rcBounds = pContext->IsBounding() ? static_cast<const CMilRectF &>(CMilRectF::sc_rcInfinite)
                                                           : pContext->GetCurrentVisual()->m_rcBounds;
        hr = pContext->Begin3D(rcViewport, rcBounds);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 57);
        }
        else
        {
            hr = SynchronizeAnimations(m_pCamera);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 61);
            }
            else
            {
                CPrerenderWalker prerender;
                CMILMatrix matView;
                bool fDepthSpan = false;
                hr = IsDepthSpanRequired(m_pCamera, &matView, &fDepthSpan);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 67);
                }
                else
                {
                    hr = prerender.RenderLightsAndPossiblyComputeDepthSpan(m_pModels, nullptr, matView, &pState->m_lightData, fDepthSpan);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 75);
                    }
                    else
                    {
                        bool fSkip = fDepthSpan;
                        hr = RenderCamera(pState, m_pCamera, fDepthSpan ? prerender.GetDepthSpan() : nullptr, &fSkip);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 86);
                        }
                        else
                        {
                            const float *m = pState->m_mat3DHomogeneousToDevice.m;
                            float rDeterminant = D2DMatrixDeterminant(&pState->m_mat3DProjection) * (m[5] * m[0] - m[4] * m[1]);
                            float rView = D2DMatrixDeterminant(&pState->m_mat3DView);
                            pState->m_cullMode = rDeterminant * rView >= 0.0f ? 2 : 3;
                            if (!fSkip)
                            {
                                CModelRenderWalker walker(pContext);
                                hr = walker.RenderModels(m_pModels, pTarget, pState, (float)m_viewport.Width, (float)m_viewport.Height);
                                if (FAILED(hr))
                                    DoStackCapture(hr, 116);
                            }
                        }
                    }
                }
            }
        }
    }

    HRESULT hrEnd = pContext->End3D();
    if (FAILED(hrEnd))
        DoStackCapture(hrEnd, 121);
    if (SUCCEEDED(hr) && FAILED(hrEnd))
        return hrEnd;
    return hr;
}
