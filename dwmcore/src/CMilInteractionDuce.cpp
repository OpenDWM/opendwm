// docs/CMilInteractionDuce.md (OpenDWM; 19041's CInteraction, as far as the drag regions use it)

#include "CMilInteractionDuce.h"
#include "CMilHoverPointerSourceDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMilVisual.h"
#include "platform/DragRegions.h"
#include "platform/Log.h"
#include "WPF.h"

#include <string.h>

CMilInteractionDuce *CMilInteractionDuce::s_pFirst = nullptr;
CMilInteractionDuce *CMilInteractionDuce::s_pLast = nullptr;
UINT CMilInteractionDuce::s_generation = 0;
UINT CMilInteractionDuce::s_lastId = 0;

CMilInteractionDuce::CMilInteractionDuce(CComposition *pComposition)
    : m_pComposition(pComposition), m_pVisual(nullptr), m_hSink(nullptr), m_hwnd(nullptr), m_hwndRoot(nullptr),
      m_pointerQueues(0), m_mouseFlags(0), m_id(++s_lastId), m_cTrackers(0),
      m_pInput(HeapNew<InteractionInput>(pComposition)),
      m_pHoverSource(nullptr), m_cContactOf(0), m_pPrev(s_pLast), m_pNext(nullptr)
{
    m_rgfRails[0] = m_rgfRails[1] = true;       // 19041's CInteractionProcessor::CInteractionProcessor (0x1800E09A4)
    memset(m_rgrgInputFlags, 0, sizeof(m_rgrgInputFlags));
    if (m_pInput)
        m_pInput->SetId(m_id);
    if (s_pLast)
        s_pLast->m_pNext = this;
    else
        s_pFirst = this;
    s_pLast = this;
}

CMilInteractionDuce::~CMilInteractionDuce()
{
    SetVisual(nullptr);
    CloseSink();
    if (m_pInput)
    {
        m_pInput->Close();
        m_pInput->Release();
    }
    if (m_pHoverSource)
        m_pHoverSource->Release();
    if (m_pPrev)
        m_pPrev->m_pNext = m_pNext;
    else
        s_pFirst = m_pNext;
    if (m_pNext)
        m_pNext->m_pPrev = m_pPrev;
    else
        s_pLast = m_pPrev;
    ++s_generation;
}

bool CMilInteractionDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_INTERACTION;
}

// 19041's CInteraction::ProcessSetInputSink (0x1800E0E68): the sink, which the kernel opened in this process for the
// command (the decoder closes that handle after it: the interaction keeps a duplicate), and the window its mouse queue
// routes to and its other queues, which the decoder read from it.
HRESULT CMilInteractionDuce::ProcessSetInputSink(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_SETINPUTSINK *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    CloseSink();
    m_hwnd = nullptr;
    m_hwndRoot = nullptr;
    m_pointerQueues = 0;
    HANDLE hSink = reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(pCmd->hSink));
    if (hSink && !DuplicateHandle(GetCurrentProcess(), hSink, GetCurrentProcess(), &m_hSink, 0, FALSE,
                                  DUPLICATE_SAME_ACCESS))
    {
        m_hSink = nullptr;
    }
    if (m_hSink)
    {
        m_hwnd = reinterpret_cast<HWND>(static_cast<UINT_PTR>(pCmd->hwnd));
        m_hwndRoot = m_hwnd ? GetAncestor(m_hwnd, GA_ROOT) : nullptr;
        if (!m_hwndRoot)
            m_hwndRoot = m_hwnd;
        m_pointerQueues = pCmd->pointerQueues;
    }
    ++s_generation;
    PlatformLog::Write(L"interaction %p: sink %p, window %p (top-level %p), pointer queues 0x%X", this, m_hSink, m_hwnd,
                       m_hwndRoot, m_pointerQueues);
    return S_OK;
}

// 19041's CInteraction::ProcessUpdateConfiguration (0x180062088), its mouse configuration (input type 4) of the first
// configuration group: the kernel's EmitUpdateMouseConfiguration (19041 win32kbase 0x1C007C1CC).
HRESULT CMilInteractionDuce::ProcessSetMouseConfiguration(CMilSlaveHandleTable *pTable,
                                                          const MILCMD_INTERACTION_SETMOUSECONFIGURATION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (m_mouseFlags != pCmd->flags)
    {
        m_mouseFlags = pCmd->flags;
        ++s_generation;
        PlatformLog::Write(L"interaction %p: mouse 0x%X", this, m_mouseFlags);
    }
    return S_OK;
}

// 19041's INTERACTION_CREATIONCOMMAND: whose it is.
HRESULT CMilInteractionDuce::ProcessSetProcess(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_SETPROCESS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (!m_pInput)
        return TraceHR(E_OUTOFMEMORY, 45056);
    m_pInput->SetProcess(pCmd->processId);
    return S_OK;
}

// 19041's CInteraction::ProcessUpdateConfiguration (0x180062088), of the other input types. Either group's is taken.
HRESULT CMilInteractionDuce::ProcessSetPointerConfiguration(CMilSlaveHandleTable *pTable,
                                                            const MILCMD_INTERACTION_SETPOINTERCONFIGURATION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (pCmd->group >= ARRAYSIZE(m_rgrgInputFlags) || pCmd->input >= MilInteractionInput::Count)
        return TraceHR(UCEERR_MALFORMEDPACKET, 45057);
    m_rgrgInputFlags[pCmd->group][pCmd->input] = pCmd->flags;
    if (m_pInput)
        m_pInput->SetConfiguration(pCmd->input, GetInputFlags(pCmd->input));
    if (m_cTrackers || m_pointerQueues)
        ++s_generation;
    return S_OK;
}

// 19041's CInteraction::ProcessUpdateRails (0x1800CFF90).
HRESULT CMilInteractionDuce::ProcessSetRails(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_SETRAILS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_rgfRails[0] = pCmd->rgfRails[0] != 0;
    m_rgfRails[1] = pCmd->rgfRails[1] != 0;
    if (m_pInput)
        m_pInput->SetRails(m_rgfRails[0], m_rgfRails[1]);
    return S_OK;
}

HRESULT CMilInteractionDuce::ProcessCapture(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTION_CAPTURE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    for (CMilInteractionDuce *p = s_pFirst; p && m_pInput; p = p->m_pNext)
    {
        if (p->m_pComposition != m_pComposition || !p->m_pInput ||
            !p->m_pInput->Capture(pCmd->pointerId, pCmd->time, m_pInput))
            continue;
        if (!p->IsContactOf(this) && p->m_cContactOf < ARRAYSIZE(p->m_rgContactOf))
            p->m_rgContactOf[p->m_cContactOf++] = m_id;
        break;
    }
    return S_OK;
}

// 19041's CInteraction::ProcessSetHoverSource (0x1800DE288).
HRESULT CMilInteractionDuce::ProcessSetHoverSource(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_INTERACTION_SETHOVERSOURCE *pCmd)
{
    CMilHoverPointerSourceDuce *pSource = nullptr;
    if (pCmd->hSource)
    {
        pSource = static_cast<CMilHoverPointerSourceDuce *>(pTable->GetResource(pCmd->hSource, TYPE_HOVERPOINTERSOURCE));
        if (!pSource)
            return TraceHR(UCEERR_MALFORMEDPACKET, 45069);
        pSource->AddRef();
    }
    if (m_pHoverSource)
        m_pHoverSource->Release();
    m_pHoverSource = pSource;
    ++s_generation;
    return S_OK;
}

bool CMilInteractionDuce::IsContactOf(const CMilInteractionDuce *p) const
{
    for (UINT i = 0; i < m_cContactOf; ++i)
    {
        if (m_rgContactOf[i] == p->m_id)
            return true;
    }
    return false;
}

CMilInteractionDuce *CMilInteractionDuce::GetOuter(UINT input) const
{
    for (CMilVisual *pVisual = m_pVisual ? m_pVisual->GetParent() : nullptr; pVisual; pVisual = pVisual->GetParent())
    {
        for (CMilInteractionDuce *p = s_pFirst; p; p = p->m_pNext)
        {
            if (p->m_pVisual == pVisual && p->IsTracked() && p->GetInputFlags(input))
                return p;
        }
    }
    return nullptr;
}

void CMilInteractionDuce::AddTracker()
{
    if (!m_cTrackers++)
        ++s_generation;
}

void CMilInteractionDuce::RemoveTracker()
{
    if (!--m_cTrackers)
        ++s_generation;
}

// 19041's CVisual::ProcessSetInteraction (0x1800E1248) and CInteraction::SetVisual (0x1800E13DC).
HRESULT CMilInteractionDuce::ProcessVisualSetInteraction(CMilVisual *pVisual, CMilSlaveHandleTable *pTable,
                                                         const MILCMD_VISUAL_SETINTERACTION *pCmd)
{
    CMilInteractionDuce *pInteraction = nullptr;
    if (pCmd->hInteraction)
    {
        pInteraction = static_cast<CMilInteractionDuce *>(pTable->GetResource(pCmd->hInteraction, TYPE_INTERACTION));
        if (!pInteraction)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44620);
    }
    // The visual's interaction until now lets go of it.
    for (CMilInteractionDuce *p = s_pFirst; p; p = p->m_pNext)
    {
        if (p != pInteraction && p->m_pVisual == pVisual)
            p->SetVisual(nullptr);
    }
    if (pInteraction)
        pInteraction->SetVisual(pVisual);
    return S_OK;
}

void CMilInteractionDuce::SetVisual(CMilVisual *pVisual)
{
    if (pVisual == m_pVisual)
        return;
    if (pVisual)
        pVisual->AddRef();
    if (m_pVisual)
        m_pVisual->Release();
    m_pVisual = pVisual;
    ++s_generation;
    PlatformLog::Write(L"interaction %p: visual %p", this, m_pVisual);
}

void CMilInteractionDuce::CloseSink()
{
    if (m_hSink)
    {
        // PORT10: the Master Input Thread's drag regions may name the sink (platform/DragRegions.h).
        DragRegions::CloseSink(m_hSink);
        m_hSink = nullptr;
    }
}
