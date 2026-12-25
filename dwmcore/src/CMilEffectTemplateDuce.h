#pragma once

// docs/EffectGraph.md: OpenDWM's effect template (type 0x4F48, command 0x4F82), 19041's CCompiledEffectTemplate: the graph
// that the effect brushes made by one effect factory draw. Not in the original.

#include "CMilSlaveResource.h"

class CEffectGraph;

class CMilEffectTemplateDuce : public CMilSlaveResource
{
public:
    explicit CMilEffectTemplateDuce(CComposition *pComposition) : m_pGraph(nullptr)
    {
        UNREFERENCED_PARAMETER(pComposition);
    }
    ~CMilEffectTemplateDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override { return type == TYPE_EFFECTTEMPLATE; }

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTTEMPLATE *pCmd);

    CEffectGraph *m_pGraph;             // nullptr: none that could be read
};
