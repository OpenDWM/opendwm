#pragma once

// docs/CMilModel3DGroupDuce.md: a list of 3D models under one optional transform (opcode 124).

#include "CMilModel3DDuce.h"

class CMilModel3DGroupDuce : public CMilModel3DDuce
{
public:
    explicit CMilModel3DGroupDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilModel3DGroupDuce() override;

    // Vtable 0x7FF4E177020.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38
    HRESULT Render(CModelRenderWalker *pWalker) override;                               // +0x58
    void PostRender(CModelRenderWalker *pWalker) override;                              // +0x60

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MODEL3DGROUP *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    UINT m_cChildren;                   // +0x28
    CMilModel3DDuce **m_rgpChildren;    // +0x30 heap array
};
static_assert(offsetof(CMilModel3DGroupDuce, m_cChildren) == 0x28, "CMilModel3DGroupDuce layout");
static_assert(sizeof(CMilModel3DGroupDuce) == 0x38, "CMilModel3DGroupDuce layout");
