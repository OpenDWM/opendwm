// OpenDWM: 19041's CVisualReferenceController (0x1800E05A8).

#include "CMilVisualReferenceControllerDuce.h"

#include "CMilSlaveHandleTable.h"
#include "CMilVisual.h"
#include "Instrumentation.h"

CMilVisualReferenceControllerDuce::~CMilVisualReferenceControllerDuce()
{
    UnRegisterNotifiers();
}

bool CMilVisualReferenceControllerDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_VISUALREFERENCECONTROLLER;
}

void CMilVisualReferenceControllerDuce::UnRegisterNotifiers()
{
    if (m_pVisual)
    {
        m_pVisual->DetachReferenceController(this);
        m_pVisual = nullptr;
    }
}

void CMilVisualReferenceControllerDuce::OnVisualDestroyed()
{
    if (m_pVisual)
    {
        m_pVisual = nullptr;
        NotifyOnChanged(NotificationEventArgs::None);
    }
}

// 19041 CVisualReferenceController::ProcessUpdate (0x1800E05A8).
// Uses a weak link to m_pVisual (19041's CWeakReference<CVisual>) because a visual holding a strong reference on this
// controller via VISUAL_SETTRANSFORMPARENT may be a descendant of m_pVisual.
HRESULT CMilVisualReferenceControllerDuce::ProcessUpdate(CMilSlaveHandleTable *pTable,
                                                         const MILCMD_VISUALREFERENCECONTROLLER *pCmd)
{
    HRESULT hr = S_OK;
    CMilVisual *pVisual = nullptr;
    if (pCmd->hVisual)
    {
        pVisual = static_cast<CMilVisual *>(pTable->GetResource(pCmd->hVisual, TYPE_VISUAL));
        if (!pVisual)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44251);
    }
    if (pVisual != m_pVisual)
    {
        if (pVisual)
            IFC(pVisual->AttachReferenceController(this), 44252);
        if (m_pVisual)
            m_pVisual->DetachReferenceController(this);
        m_pVisual = pVisual;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}
