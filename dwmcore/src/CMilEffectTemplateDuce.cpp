// docs/EffectGraph.md (OpenDWM)

#include "CMilEffectTemplateDuce.h"

#include "CMilSharedSectionDuce.h"
#include "CMilSlaveHandleTable.h"
#include "EffectGraph.h"
#include "Instrumentation.h"
#include "WPF.h"

CMilEffectTemplateDuce::~CMilEffectTemplateDuce()
{
    if (m_pGraph)
        WPF::g_pProcessHeap->Free(m_pGraph);
}

// 19041's CCompiledEffectTemplate::ProcessUpdate, which hands the description to a thread that compiles it.
HRESULT CMilEffectTemplateDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTTEMPLATE *pCmd)
{
    const auto *pSection =
        static_cast<const CMilSharedSectionDuce *>(pTable->GetResource(pCmd->hSection, TYPE_SHAREDSECTION));
    const BYTE *pb = pSection ? pSection->Resolve(pCmd->ibDescription, pCmd->cbDescription) : nullptr;
    if (!pb)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44810);
    CEffectGraph *pGraph = nullptr;
    HRESULT hr = CEffectGraph::Create(pb, pCmd->cbDescription, &pGraph);
    if (FAILED(hr))
        return TraceHR(hr, 44811);
    if (m_pGraph)
        WPF::g_pProcessHeap->Free(m_pGraph);
    m_pGraph = pGraph;
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}
