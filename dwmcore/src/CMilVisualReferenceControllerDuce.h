#pragma once

// OpenDWM: 19041's CVisualReferenceController (type 199, command 0x200): holds a reference to a CVisual so another
// visual's VISUAL_SETTRANSFORMPARENT (0x1B1) can point to it.

#include "CMilSlaveResource.h"

class CMilVisual;

class CMilVisualReferenceControllerDuce : public CMilSlaveResource
{
public:
    explicit CMilVisualReferenceControllerDuce(CComposition *pComposition) : m_pVisual(nullptr)
    {
        UNREFERENCED_PARAMETER(pComposition);
    }
    ~CMilVisualReferenceControllerDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_VISUALREFERENCECONTROLLER *pCmd);
    // Called by CMilVisual::~CMilVisual() when the referenced visual is destroyed (weak reference, matching 19041's
    // CWeakReference<CVisual> so a visual referencing its ancestor via this controller never forms a ref cycle).
    void OnVisualDestroyed();

    CMilVisual *m_pVisual;      // weak pointer to visual (cleared by OnVisualDestroyed), or nullptr
};
