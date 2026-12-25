#pragma once

// docs/CMilScene3DDuce.md: a 3D scene (opcode 122): a model group seen through a camera into a 2D viewport, which can
// come from a rect value resource. Drawn by the render data's DrawScene3D (layer 9).

#include "CMilSlaveResource.h"
#include "TMilSlaveValue.h"

class CMilModel3DGroupDuce;
class CMilCameraDuce;
class CMILMatrix;
class CDrawingContext;
struct IRenderTargetInternal;
struct CContextState;

class CMilScene3DDuce : public CMilSlaveResource
{
public:
    explicit CMilScene3DDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilScene3DDuce() override;

    // Vtable 0x7FF4E176F80.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SCENE3D *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    HRESULT SynchronizeAnimatedFields();
    HRESULT RenderScene3D(CDrawingContext *pContext, IRenderTargetInternal *pTarget, CContextState *pState);

private:
    HRESULT RenderCamera(CContextState *pState, CMilSlaveResource *pCamera, const float *pDepthSpan, bool *pfSkip);
    HRESULT IsDepthSpanRequired(CMilSlaveResource *pCamera, CMILMatrix *pViewTransform, bool *pfRequired);
    HRESULT SynchronizeAnimations(CMilSlaveResource *pCamera);

public:
    CMilModel3DGroupDuce *m_pModels;            // +0x20
    CMilCameraDuce *m_pCamera;                  // +0x28
    MilPointAndSizeD m_viewport;                // +0x30
    CMilSlaveRect *m_pViewportAnimations;       // +0x50
};
static_assert(offsetof(CMilScene3DDuce, m_viewport) == 0x30, "CMilScene3DDuce layout");
static_assert(offsetof(CMilScene3DDuce, m_pViewportAnimations) == 0x50, "CMilScene3DDuce layout");
static_assert(sizeof(CMilScene3DDuce) == 0x58, "CMilScene3DDuce layout");
