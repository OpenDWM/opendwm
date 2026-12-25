// docs/CMilExpressionManager.md (OpenDWM; 10240's CExpressionManager)

#include "CMilExpressionManager.h"

#include "CComposition.h"
#include "CMilBaseExpressionDuce.h"
#include "CMilInteractionTrackerDuce.h"
#include "CMilSlaveHandleTable.h"
#include "Instrumentation.h"

CMilExpressionManager::CMilExpressionManager()
    : m_targetsVersion(0), m_frame(0), m_cPlaying(0), m_fUpdating(false), m_fChanged(TRUE), m_fAgain(false),
      m_skippedAfter(~0ull), m_qpcSkipped(0)
{
    memset(m_rgpTargets, 0, sizeof(m_rgpTargets));
}

// 10240's CExpressionManager::~CExpressionManager (0x180100B2C). The state changes not sent are dropped.
CMilExpressionManager::~CMilExpressionManager()
{
    for (UINT i = 0; i < m_queue.GetCount(); ++i)
        m_queue[i].pExpression->Release();
}

// 10240's CExpressionManager::RegisterExpression (0x1801024FC): appended, and keyed by its target (channel, handle,
// property) for QueryObjectPropertyValue.
HRESULT CMilExpressionManager::RegisterExpression(CMilBaseExpressionDuce *pExpression)
{
    HRESULT hr = m_registered.Add(pExpression);
    if (FAILED(hr))
        return TraceHR(hr, 44601);
    CMilBaseExpressionDuce **ppFirst = &m_rgpTargets[GetTargetBucket(pExpression->m_hTarget, pExpression->m_property)];
    pExpression->m_pNextOfTarget = *ppFirst;
    *ppFirst = pExpression;
    if (CMilSlaveHandleTable *pTable = pExpression->m_pChannel ? pExpression->m_pChannel->GetChannelTable() : nullptr)
        pTable->m_fHasExpressions = true;
    SetChanged();
    return S_OK;
}

// 10240's CExpressionManager::UnregisterExpression (0x180103250): one that is not registered (its binding broken) loses
// its target flag.
void CMilExpressionManager::UnregisterExpression(CMilBaseExpressionDuce *pExpression)
{
    SetChanged();
    if (!m_registered.Remove(pExpression))
    {
        pExpression->m_fHasTarget = false;
        return;
    }
    CMilBaseExpressionDuce **pp = &m_rgpTargets[GetTargetBucket(pExpression->m_hTarget, pExpression->m_property)];
    while (*pp && *pp != pExpression)
        pp = &(*pp)->m_pNextOfTarget;
    if (*pp)
        *pp = pExpression->m_pNextOfTarget;
    pExpression->m_pNextOfTarget = nullptr;
    ++m_targetsVersion;
}

// 10240's CExpressionManager::QueueAnimationStateChange (0x180102414): with a reference until it is sent. 10240 skips
// an expression being destroyed (no references); ours queue none then.
HRESULT CMilExpressionManager::QueueAnimationStateChange(UINT event, CMilBaseExpressionDuce *pExpression)
{
    StateChange change = {event, pExpression};
    HRESULT hr = m_queue.Add(change);
    if (FAILED(hr))
        return TraceHR(hr, 44602);
    pExpression->AddRef();
    return S_OK;
}

// 10240's pass in CCrossThreadComposition::PreRender (0x1800212F0): failures are dropped. The queue goes in order; an
// expression a message releases may unregister.
// OpenDWM: 10240 computes every expression at every frame. The same inputs give the same values, so ours computes them
// only after a change (SetChanged: a command of a channel with expressions, 10240's animations, the hover point, an
// expression's own value, a tracker), while something plays, and once more after that, for what a pass leaves in an
// animation. m_frame stays the last pass's that computed, for what is computed between the frames.
void CMilExpressionManager::Update(CComposition *pComposition)
{
    ++m_frame;
    m_fUpdating = true;
    if (CMilInteractionTrackerDuce::TakeAllInput(pComposition) || IsPlaying())
        SetChanged();
    const bool fChanged = InterlockedExchange(&m_fChanged, FALSE) != FALSE;
    if (fChanged || m_fAgain)
    {
        m_fAgain = fChanged;
        for (UINT i = 0; i < m_registered.GetCount(); ++i)
        {
            bool fCycle = false;
            m_registered[i]->CalculateValue(&m_stack, m_frame, &fCycle);
        }
    }
    else
    {
        m_skippedAfter = --m_frame;
        m_qpcSkipped = pComposition->GetFrameTime();
    }
    CMilInteractionTrackerDuce::UpdateAll(pComposition);
    m_fUpdating = false;
    while (m_queue.GetCount())
    {
        StateChange change = m_queue[0];
        m_queue.RemoveAt(0);
        change.pExpression->NotifyAnimationStateChanged(change.event);
        change.pExpression->Release();
    }
}

// An expression that is computed may unregister others: the chain is then walked from its start, where those computed
// this frame have nothing more to do.
HRESULT CMilExpressionManager::CalculateTargetsOf(IMilServerChannel *pChannel, UINT h, UINT property,
                                                  CMilExpressionValueStack *pStack, UINT64 frame)
{
    CMilBaseExpressionDuce *const *ppFirst = &m_rgpTargets[GetTargetBucket(h, property)];
    for (CMilBaseExpressionDuce *p = *ppFirst; p;)
    {
        const UINT version = m_targetsVersion;
        if (p->IsTarget(pChannel, h, property))
        {
            bool fCycle = false;
            HRESULT hr = p->CalculateValue(pStack, frame, &fCycle);
            if (FAILED(hr))
                return hr == E_INVALIDARG ? hr : TraceHR(hr, 44603);
        }
        p = version == m_targetsVersion ? p->m_pNextOfTarget : *ppFirst;
    }
    return S_OK;
}
