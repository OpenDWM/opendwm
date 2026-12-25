// docs/CMilVisualGroupDuce.md

#include "CMilVisualGroupDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMilVisual.h"

// 0x7FF4E14E018 CMilVisualGroupDuce::CMilVisualGroupDuce
// The factory does not zero the object.
CMilVisualGroupDuce::CMilVisualGroupDuce(CComposition *pComposition)
{
    m_pComposition = pComposition;
    m_cIncluded = 0;
    m_cExcluded = 0;
    m_rgpIncluded = nullptr;
    m_rgpExcluded = nullptr;
    m_rgExcludedSaved = nullptr;
    m_rgIncludedSaved = nullptr;
}

// 0x7FF4E14E0A4 CMilVisualGroupDuce::~CMilVisualGroupDuce
CMilVisualGroupDuce::~CMilVisualGroupDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E14E7EC CMilVisualGroupDuce::IsOfType
bool CMilVisualGroupDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_VISUALGROUP;
}

// 0x7FF4E14E438 CMilVisualGroupDuce::UnRegisterNotifiers
void CMilVisualGroupDuce::UnRegisterNotifiers()
{
    if (m_rgpIncluded)
    {
        UnRegisterNNotifiersInternal(m_rgpIncluded, m_cIncluded);
        WPF::g_pProcessHeap->Free(m_rgpIncluded);
        m_rgpIncluded = nullptr;
        WPF::g_pProcessHeap->Free(m_rgIncludedSaved);
        m_rgIncludedSaved = nullptr;
    }
    m_cIncluded = 0;
    if (m_rgpExcluded)
    {
        UnRegisterNNotifiersInternal(m_rgpExcluded, m_cExcluded);
        WPF::g_pProcessHeap->Free(m_rgpExcluded);
        m_rgpExcluded = nullptr;
        WPF::g_pProcessHeap->Free(m_rgExcludedSaved);
        m_rgExcludedSaved = nullptr;
    }
    m_cExcluded = 0;
}

// 0x7FF4E14E19C CMilVisualGroupDuce::ProcessUpdate
HRESULT CMilVisualGroupDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_VISUALGROUP *pCmd,
                                           const void *pvData, UINT cbData)
{
    HRESULT hr;
    MILCMD_VISUALGROUP cmd = *pCmd;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);

    UnRegisterNotifiers();

    IFC(UnmarshalResourceArray(pbData, cbData, cmd.cbIncluded, TYPE_VISUAL, 0, m_cIncluded, m_rgpIncluded, pTable,
                               false),
        228);
    IFC(UnmarshalResourceArray(pbData, cbData, cmd.cbExcluded, TYPE_VISUAL, 0, m_cExcluded, m_rgpExcluded, pTable,
                               false),
        243);
    if (m_cIncluded)
        IFC(WPF::HrMallocClear(0, sizeof(VisualGroupSavedParameter), m_cIncluded, reinterpret_cast<void **>(&m_rgIncludedSaved)), 251);
    if (m_cExcluded)
        IFC(WPF::HrMallocClear(0, sizeof(VisualGroupSavedParameter), m_cExcluded, reinterpret_cast<void **>(&m_rgExcludedSaved)), 260);
    IFC(RegisterNotifiers(pTable), 264);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E14E304 CMilVisualGroupDuce::RegisterNotifiers
// The visuals know their groups (no references either way): a dying visual removes itself.
HRESULT CMilVisualGroupDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNNotifiersInternal(m_rgpIncluded, m_cIncluded), 296);
    IFC(RegisterNNotifiersInternal(m_rgpExcluded, m_cExcluded), 297);
Cleanup:
    return hr;
}

// 0x7FF4E14E360 CMilVisualGroupDuce::RegisterNNotifiersInternal
HRESULT CMilVisualGroupDuce::RegisterNNotifiersInternal(CMilVisual **ppVisuals, UINT cVisuals)
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < cVisuals; i++)
    {
        hr = ppVisuals[i]->RegisterVisualGroup(this);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 325);
            UnRegisterNNotifiersInternal(ppVisuals, i);
            break;
        }
    }
    return hr;
}

// 0x7FF4E14E3EC CMilVisualGroupDuce::UnRegisterNNotifiersInternal
void CMilVisualGroupDuce::UnRegisterNNotifiersInternal(CMilVisual **ppVisuals, UINT cVisuals)
{
    for (UINT i = 0; i < cVisuals; i++)
    {
        ppVisuals[i]->UnregisterVisualGroup(this);
        ppVisuals[i] = nullptr;
    }
}

// 0x7FF4E14E0D0 CMilVisualGroupDuce::RemoveVisual
// A visual of the group is going away.
HRESULT CMilVisualGroupDuce::RemoveVisual(CMilVisual *pVisual)
{
    HRESULT hr;
    IFC(RemoveVisualInternal(m_rgpIncluded, &m_cIncluded, pVisual), 139);
    IFC(RemoveVisualInternal(m_rgpExcluded, &m_cExcluded, pVisual), 140);
Cleanup:
    return hr;
}

// 0x7FF4E14E140 CMilVisualGroupDuce::RemoveVisualInternal
// Oddity, kept: the saved parameters are not shifted with the visuals.
HRESULT CMilVisualGroupDuce::RemoveVisualInternal(CMilVisual **ppVisuals, UINT *pcVisuals, CMilVisual *pVisual)
{
    UINT c = *pcVisuals;
    for (UINT i = 0; i < c; i++)
    {
        if (ppVisuals[i] == pVisual)
        {
            memmove(&ppVisuals[i], &ppVisuals[i + 1], sizeof(CMilVisual *) * (c - i - 1));
            --*pcVisuals;
            break;
        }
    }
    return S_OK;
}

// 0x7FF4E14E4D4 CMilVisualGroupDuce::AddRenderParameters
// Gives the included visuals the parameter and takes it from the excluded ones, saving what each had.
HRESULT CMilVisualGroupDuce::AddRenderParameters(VisualContextualizedOpacityData *pData)
{
    HRESULT hr = S_OK;
    MilVisualRenderParameterType::Enum type = static_cast<MilVisualRenderParameterType::Enum>(pData->parameter.type);

    for (UINT i = 0; i < m_cIncluded; i++)
    {
        CMilVisual *pVisual = m_rgpIncluded[i];
        VisualGroupSavedParameter &saved = m_rgIncludedSaved[i];
        saved.flags ^= (saved.flags ^ (pVisual->m_visualFlags >> 1)) & 2;
        MilVisualRenderParameter *pExisting = pVisual->FindRenderParameter(type, nullptr);
        if (pExisting)
        {
            memcpy(&saved.saved, pExisting, sizeof(saved.saved));
            saved.flags |= 1;
        }
        else
        {
            saved.flags &= ~1;
        }
        hr = pVisual->AddRenderParameter(&pData->parameter);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 443);
            return hr;
        }
        pVisual->m_visualFlags |= MilVisualFlags::HasContextualizedOpacity;
    }

    for (UINT i = 0; i < m_cExcluded; i++)
    {
        CMilVisual *pVisual = m_rgpExcluded[i];
        VisualGroupSavedParameter &saved = m_rgExcludedSaved[i];
        saved.flags ^= (saved.flags ^ (pVisual->m_visualFlags >> 1)) & 2;
        MilVisualRenderParameter *pExisting = pVisual->FindRenderParameter(type, nullptr);
        if (pExisting)
        {
            memcpy(&saved.saved, pExisting, sizeof(saved.saved));
            saved.flags |= 1;
            hr = pVisual->RemoveRenderParameter(&pData->parameter);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 461);
                return hr;
            }
        }
        else
        {
            saved.flags &= ~1;
        }
        pVisual->m_visualFlags &= ~MilVisualFlags::HasContextualizedOpacity;
    }
    return hr;
}

// 0x7FF4E14E678 CMilVisualGroupDuce::RemoveRenderParameters
// Restores the parameters and flags AddRenderParameters saved (excluded visuals first).
HRESULT CMilVisualGroupDuce::RemoveRenderParameters(VisualContextualizedOpacityData *pData)
{
    HRESULT hr = S_OK;
    MilVisualRenderParameterType::Enum type = static_cast<MilVisualRenderParameterType::Enum>(pData->parameter.type);

    for (UINT i = 0; i < m_cExcluded; i++)
    {
        CMilVisual *pVisual = m_rgpExcluded[i];
        VisualGroupSavedParameter &saved = m_rgExcludedSaved[i];
        if (saved.flags & 1)
        {
            memcpy(pVisual->FindRenderParameter(type, nullptr), &saved.saved, sizeof(saved.saved));
            saved.flags &= ~1;
        }
        else
        {
            hr = pVisual->RemoveRenderParameter(&pData->parameter);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 513);
                return hr;
            }
        }
        pVisual->m_visualFlags ^= (pVisual->m_visualFlags ^ (2 * saved.flags)) & MilVisualFlags::HasContextualizedOpacity;
    }

    for (UINT i = 0; i < m_cIncluded; i++)
    {
        CMilVisual *pVisual = m_rgpIncluded[i];
        VisualGroupSavedParameter &saved = m_rgIncludedSaved[i];
        if (saved.flags & 1)
        {
            memcpy(pVisual->FindRenderParameter(type, nullptr), &saved.saved, sizeof(saved.saved));
            saved.flags &= ~1;
        }
        else
        {
            hr = pVisual->RemoveRenderParameter(&pData->parameter);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 536);
                return hr;
            }
        }
        pVisual->m_visualFlags ^= (pVisual->m_visualFlags ^ (2 * saved.flags)) & MilVisualFlags::HasContextualizedOpacity;
    }
    return hr;
}
