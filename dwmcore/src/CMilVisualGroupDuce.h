#pragma once

// docs/CMilVisualGroupDuce.md: two lists of visuals (the magnifier's filter list). While the drawing code renders with
// a group, AddRenderParameters gives the first list's visuals a render parameter (the contextualized opacity) and takes
// it from the second's; RemoveRenderParameters restores what they had.

#include "CMilSlaveResource.h"

class CMilVisual;

// What AddRenderParameters changed on one visual, so that RemoveRenderParameters can restore it (88 bytes).
struct VisualGroupSavedParameter
{
    BYTE flags;                             // +0x00 bit 0: the visual had a parameter of the type (saved below);
                                            // bit 1: its HasContextualizedOpacity flag
    BYTE reserved01[0x2F];
    MilVisualRenderParameter saved;         // +0x30
};
static_assert(sizeof(VisualGroupSavedParameter) == 88, "VisualGroupSavedParameter layout");

// The argument of AddRenderParameters / RemoveRenderParameters: the parameter at +0x08.
struct VisualContextualizedOpacityData
{
    BYTE reserved00[8];
    MilVisualRenderParameter parameter;     // +0x08
    BYTE reserved30[0x28];
};
static_assert(sizeof(VisualContextualizedOpacityData) == 0x58, "VisualContextualizedOpacityData layout");

class CMilVisualGroupDuce : public CMilSlaveResource
{
public:
    explicit CMilVisualGroupDuce(CComposition *pComposition);
    ~CMilVisualGroupDuce() override;

    // Vtable 0x7FF4E177940.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_VISUALGROUP *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    HRESULT RemoveVisual(CMilVisual *pVisual);
    HRESULT AddRenderParameters(VisualContextualizedOpacityData *pData);
    HRESULT RemoveRenderParameters(VisualContextualizedOpacityData *pData);

private:
    HRESULT RemoveVisualInternal(CMilVisual **ppVisuals, UINT *pcVisuals, CMilVisual *pVisual);
    HRESULT RegisterNNotifiersInternal(CMilVisual **ppVisuals, UINT cVisuals);
    void UnRegisterNNotifiersInternal(CMilVisual **ppVisuals, UINT cVisuals);

public:
    CComposition *m_pComposition;                   // +0x20
    UINT m_cIncluded;                               // +0x28
    CMilVisual **m_rgpIncluded;                     // +0x30 the visuals that get the parameter
    VisualGroupSavedParameter *m_rgIncludedSaved;   // +0x38
    UINT m_cExcluded;                               // +0x40
    CMilVisual **m_rgpExcluded;                     // +0x48 the visuals that lose it
    VisualGroupSavedParameter *m_rgExcludedSaved;   // +0x50
};
static_assert(offsetof(CMilVisualGroupDuce, m_cIncluded) == 0x28, "CMilVisualGroupDuce layout");
static_assert(offsetof(CMilVisualGroupDuce, m_cExcluded) == 0x40, "CMilVisualGroupDuce layout");
static_assert(sizeof(CMilVisualGroupDuce) == 0x58, "CMilVisualGroupDuce layout");
