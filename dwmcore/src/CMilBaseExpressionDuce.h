#pragma once

// docs/CMilBaseExpressionDuce.md: OpenDWM's base expression (abstract type 0x4F26), 10240's CBaseExpression: what
// expressions (CMilExpressionDuce) and keyframe animations (CMilKeyframeAnimationDuce) share. Each frame it computes a
// typed value (its derived class's worker) and sets its target's property to it, whole or through a mask of the
// target's floats; it tells its application when its state changes (CMilNotifier). Not in the original.

#include "CMilExpressionValue.h"
#include "CMilNotifier.h"
#include "CMilSlaveResource.h"

class CMilExpressionValueStack;
class CMilSlaveHandleTable;
class IMilServerChannel;

class CMilBaseExpressionDuce : public CMilSlaveResource
{
public:
    ~CMilBaseExpressionDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    // The value for the frame, once per frame: the worker's, else the target's own; then set on the target. A
    // computation that comes back to an expression being computed sets *pfCycle and leaves it as it was. Nothing is left
    // on the stack.
    HRESULT CalculateValue(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle);

    // Its value for the frame, for another resource that owns it and not for a target: left on the stack.
    HRESULT CalculateDetached(CMilExpressionValueStack *pStack, UINT64 frame);
    // An interaction tracker lets go of it: its target keeps its value, and it takes no more frames.
    void Detach();

    HRESULT ProcessSetTarget(IMilServerChannel *pChannel, const MILCMD_BASEEXPRESSION_SETTARGET *pCmd);
    HRESULT ProcessSetTarget19041(IMilServerChannel *pChannel, const MILCMD_BASEEXPRESSION_SETTARGET19041 *pCmd);
    virtual HRESULT ProcessSetBindingBroken(const MILCMD_BASEEXPRESSION_SETBINDINGBROKEN *pCmd);
    // PORT10: 19041's initial value expressions: computed once, before this one's first value, each for its own target.
    HRESULT ProcessAddInitialValueExpressions(CMilSlaveHandleTable *pTable,
                                              const MILCMD_BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS *pCmd,
                                              const void *pvData, UINT cbData);
    // It is such an expression of another one: CMilExpressionManager does not compute it.
    HRESULT ProcessSetInitialValueExpression();
    HRESULT ProcessSetCallbackId(IMilServerChannel *pChannel, const MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID *pCmd);

    // The application told of a MilExpressionEvent, with its target's value (CMilExpressionManager's queue, and at once
    // when its target goes).
    HRESULT NotifyAnimationStateChanged(UINT event);

    // Whether it sets this property (CMilExpressionManager::RegisterExpression's key).
    bool IsTarget(IMilServerChannel *pChannel, UINT hTarget, UINT property) const
    {
        return m_pChannel == pChannel && m_hTarget == hTarget && m_property == property;
    }

    // Its state, and the change queued for its application (10240's CExpressionManager::QueueAnimationStateChange).
    HRESULT QueueStateChange(UINT event);

    // A resource of its channel (10240's CComposition::ResolveExpressionTargetReference and
    // ResolveExpressionSourceReference, by the channel's handle).
    HRESULT ResolveResource(UINT h, CMilSlaveResource **ppResource, MIL_RESOURCE_TYPE *pType) const;

protected:
    explicit CMilBaseExpressionDuce(CComposition *pComposition);

    // 10240's vtable +0x68: the value pushed on the stack (S_OK), or none of its own (S_FALSE, 10240's 1).
    virtual HRESULT CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle) = 0;
    // 10240's vtable +0x70: whether a value it has is computed again.
    virtual bool MustRecomputeValue() const { return true; }

    // Base expressions of the channel by their handles, with references; those before a bad handle stay.
    static HRESULT AddExpressions(CMilSlaveHandleTable *pTable, UINT cExpressions, const void *pvData, UINT cbData,
                                  DynArray<CMilBaseExpressionDuce *, 0> *pExpressions);
    HRESULT CalculateInitialValues(CMilExpressionValueStack *pStack, UINT64 frame);

    // 10240's SetChannelHandle (0x18010EA64): the channel of its first command; another one's is E_INVALIDARG.
    HRESULT SetChannel(IMilServerChannel *pChannel);
    virtual HRESULT SetOutputValue(const CMilExpressionValue &value);
    bool TryGetTargetValue(CMilExpressionValue *pValue) const;
    HRESULT ApplyTargetMask(CMilExpressionValue *pValue) const;
    // Whether it plays, in CMilExpressionManager's count, which keeps frames coming.
    void SetCounted(bool fCounted);

public:
    CComposition *m_pComposition;           // no reference
    CMilNotifier m_notifier;                // 10240's CNotificationResource
    CMilExpressionValue m_output;           // the last value (+0x30)
    UINT m_outputType;                      // MilExpressionType (+0x48)
    UINT m_outputKind;                      // MilExpressionKind
    UINT64 m_computingFrame;                // (+0x50)
    UINT64 m_computedFrame;                 // (+0x58)
    IMilServerChannel *m_pChannel;          // a reference: the channel its handles are of (+0x60, a handle in 10240)
    bool m_fHasTarget;                      // (+0x64) registered with the composition's CMilExpressionManager
    HMIL_RESOURCE m_hTarget;                // (+0x68)
    UINT m_property;                        // (+0x6C)
    bool m_fMask;                           // (+0x70, a pointer in 10240) only the target's floats m_mask names
    MilExpressionSwizzle m_mask;
    CMilBaseExpressionDuce *m_pNextOfTarget;    // CMilExpressionManager::m_rgpTargets
    UINT m_state;                           // (+0x80) the last MilExpressionEvent
    bool m_fCounted;
    bool m_fDetached;                       // (19041's +0xD0, 1, turned around)
    DynArray<CMilBaseExpressionDuce *, 0> m_initialValueExpressions;    // references (19041's +0xD8)
    bool m_fInitialValueExpression;         // another one's (19041's +0xD0, 8)
    bool m_fInitialValuesSet;               // (19041's +0xD0, 0x20)
};
