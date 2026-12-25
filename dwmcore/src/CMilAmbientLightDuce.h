#pragma once

// docs/CMilAmbientLightDuce.md: an ambient light (opcode 125), a 3D model whose colour can come from a colour value
// resource. Its realisation is the CMILLightAmbient embedded at +0x40.

#include "CMilModel3DDuce.h"
#include "CMILLight.h"
#include "TMilSlaveValue.h"

class CMilAmbientLightDuce : public CMilModel3DDuce
{
public:
    explicit CMilAmbientLightDuce(CComposition *pComposition) : m_pColorAnimations(nullptr)
    {
        UNREFERENCED_PARAMETER(pComposition);
    }
    ~CMilAmbientLightDuce() override;

    // Vtable 0x7FF4E1775D0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38
    HRESULT PreRender(CPrerenderWalker *pWalker, CMILMatrix *pTransform) override;      // +0x50

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_AMBIENTLIGHT *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    HRESULT SynchronizeAnimatedFields();
    HRESULT GetRealization(CMILLightAmbient **ppLight);

    D3DCOLORVALUE m_color;              // +0x28
    CMilSlaveColor *m_pColorAnimations; // +0x38
    CMILLightAmbient m_light;           // +0x40
};
static_assert(offsetof(CMilAmbientLightDuce, m_color) == 0x28, "CMilAmbientLightDuce layout");
static_assert(offsetof(CMilAmbientLightDuce, m_light) == 0x40, "CMilAmbientLightDuce layout");
static_assert(sizeof(CMilAmbientLightDuce) == 0x58, "CMilAmbientLightDuce layout");
