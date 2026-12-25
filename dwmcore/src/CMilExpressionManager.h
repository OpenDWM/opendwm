#pragma once

// docs/CMilExpressionManager.md: OpenDWM's expression manager, 10240's CExpressionManager, one in each composition
// (CComposition::m_expressionManager): the base expressions with a target, computed each frame after the animations
// (Update), the state changes their applications are told of after that, and the count of keyframe animations that
// play, which keeps frames coming. Not in the original.

#include "CMilExpressionValueStack.h"
#include "DynArray.h"

class CComposition;
class CMilBaseExpressionDuce;
class IMilServerChannel;

class CMilExpressionManager
{
public:
    CMilExpressionManager();
    ~CMilExpressionManager();

    HRESULT RegisterExpression(CMilBaseExpressionDuce *pExpression);
    void UnregisterExpression(CMilBaseExpressionDuce *pExpression);
    HRESULT QueueAnimationStateChange(UINT event, CMilBaseExpressionDuce *pExpression);

    // The frame's pass (10240's CCrossThreadComposition::PreRender, after ProcessAnimateResources): every registered
    // expression computed, then its interaction trackers completed, then the queued state changes sent. When nothing
    // the expressions read has changed since a pass that changed nothing, they are not computed: their values are
    // the ones their targets have.
    void Update(CComposition *pComposition);

    // Something the expressions may read changed: a command, an animation, a pointer (any thread).
    void SetChanged() { m_fChanged = TRUE; }
    // The time of the last pass that computed nothing, when pass `frame` was the last before it that did; else 0.
    UINT64 GetSkippedTime(UINT64 frame) const { return frame == m_skippedAfter ? m_qpcSkipped : 0; }

    // Computes the expressions that set this property, the last registered first (10240's
    // CExpressionValueStack::QueryObjectPropertyValue, by its target map). The first failure is returned.
    HRESULT CalculateTargetsOf(IMilServerChannel *pChannel, UINT h, UINT property, CMilExpressionValueStack *pStack,
                               UINT64 frame);

    // The keyframe animations that play (10240's +0x60).
    void AddPlaying() { ++m_cPlaying; }
    void RemovePlaying() { --m_cPlaying; }
    bool IsPlaying() const { return m_cPlaying > 0; }

    UINT64 GetFrame() const { return m_frame; }
    bool IsUpdating() const { return m_fUpdating; }
    CMilExpressionValueStack *GetStack() { return &m_stack; }

private:
    static const UINT c_cTargetBuckets = 256;
    static UINT GetTargetBucket(UINT h, UINT property) { return (h * 31 + property) % c_cTargetBuckets; }

    struct StateChange
    {
        UINT event;                             // MilExpressionEvent
        CMilBaseExpressionDuce *pExpression;    // a reference
    };

    DynArray<CMilBaseExpressionDuce *, 0> m_registered;     // no references: each unregisters as it goes
    // The same, by target: the last registered first (CMilBaseExpressionDuce::m_pNextOfTarget).
    CMilBaseExpressionDuce *m_rgpTargets[c_cTargetBuckets];
    UINT m_targetsVersion;                      // raised when one unregisters
    DynArray<StateChange, 0> m_queue;
    CMilExpressionValueStack m_stack;
    UINT64 m_frame;                             // the pass's number (10240 uses the composition's frame number)
    int m_cPlaying;
    bool m_fUpdating;                           // the expressions and trackers are being computed
    volatile LONG m_fChanged;                   // SetChanged, since the last pass that computed
    bool m_fAgain;                              // that pass followed a change
    UINT64 m_skippedAfter;                      // GetSkippedTime's
    UINT64 m_qpcSkipped;
};
