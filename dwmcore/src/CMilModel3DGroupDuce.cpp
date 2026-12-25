// docs/CMilModel3DGroupDuce.md

#include "CMilModel3DGroupDuce.h"
#include "CContextState.h"
#include "CModelWalker.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0E68E4 CMilModel3DGroupDuce::~CMilModel3DGroupDuce
CMilModel3DGroupDuce::~CMilModel3DGroupDuce()
{
    CMilModel3DGroupDuce::UnRegisterNotifiers();
}

// 0x7FF4E0E6060 CMilModel3DGroupDuce::IsOfType
bool CMilModel3DGroupDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_MODEL3DGROUP || type == TYPE_MODEL3D;
}

// 0x7FF4E0E6148 CMilModel3DGroupDuce::UnRegisterNotifiers
void CMilModel3DGroupDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pTransform);
    if (m_rgpChildren)
    {
        UnRegisterNNotifiersInternal(reinterpret_cast<CMilSlaveResource **>(m_rgpChildren), m_cChildren);
        WPF::g_pProcessHeap->Free(m_rgpChildren);
        m_rgpChildren = nullptr;
    }
    m_cChildren = 0;
}

// 0x7FF4E0E7188 CMilModel3DGroupDuce::ProcessUpdate
HRESULT CMilModel3DGroupDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MODEL3DGROUP *pCmd,
                                            const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    MILCMD_MODEL3DGROUP cmd = *pCmd;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);

    UnRegisterNotifiers();
    if (cmd.hTransform)
    {
        m_pTransform = static_cast<CMilTransform3DDuce *>(pTable->GetResource(cmd.hTransform, TYPE_TRANSFORM3D));
        if (!m_pTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 426);
    }
    else
    {
        m_pTransform = nullptr;
    }

    {
        CMilSlaveResource **ppChildren;
        hr = UnmarshalResourceArray(pbData, cbData, cmd.cbChildren, TYPE_MODEL3D, 0, m_cChildren, ppChildren, pTable,
                                    false);
        m_rgpChildren = reinterpret_cast<CMilModel3DDuce **>(ppChildren);
        IFC(hr, 448);
    }
    IFC(RegisterNotifiers(pTable), 451);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0E726C CMilModel3DGroupDuce::RegisterNotifiers
HRESULT CMilModel3DGroupDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pTransform), 475);
    IFC(RegisterNNotifiersInternal(reinterpret_cast<CMilSlaveResource **>(m_rgpChildren), m_cChildren), 476);
Cleanup:
    return hr;
}

// 0x7FF4E0E7858 CMilModel3DGroupDuce::Render
HRESULT CMilModel3DGroupDuce::Render(CModelRenderWalker *pWalker)
{
    HRESULT hr = S_OK;
    if (m_pTransform)
    {
        CMILMatrix matrix;
        hr = m_pTransform->GetRealization(&matrix);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 30);
            return hr;
        }
        hr = pWalker->m_matrixStack.Push(&matrix, true);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 31);
            return hr;
        }
        pWalker->m_matrixStack.Top(reinterpret_cast<CBaseMatrix *>(&pWalker->m_pState->m_mat3DWorld));
    }
    return hr;
}

// 0x7FF4E0E78D4 CMilModel3DGroupDuce::PostRender
void CMilModel3DGroupDuce::PostRender(CModelRenderWalker *pWalker)
{
    if (m_pTransform)
    {
        pWalker->m_matrixStack.Pop();
        pWalker->m_matrixStack.Top(reinterpret_cast<CBaseMatrix *>(&pWalker->m_pState->m_mat3DWorld));
    }
}
