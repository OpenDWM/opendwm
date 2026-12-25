#pragma once

// docs/CMilInteractionTrackerDuce.md: OpenDWM's interaction tracker (type 0x4F4E, commands 0x4F8C-0x4F9A), 19041's
// CInteractionTracker: a position and a scale with limits that its application's requests, impulses and animations
// move, with inertia, and that expressions read. The wheel and contacts over its sources' visuals move it too. It tells
// its application of its states and values. Trackers bound to each other (19041's CInteractionTrackerBindingManager)
// move as one. Not in the original.

#include "CMilExpressionValue.h"
#include "CMilNotifier.h"
#include "CMilSlaveResource.h"
#include "DynArray.h"
#include "TrackerMotion.h"
#include "platform/InteractionInput.h"

class CMilBaseExpressionDuce;
class CMilConditionalExpressionDuce;
class CMilExpressionValueStack;
class CMilInteractionDuce;
class CMilInteractionSourceDuce;
class CMilNaturalAnimationDuce;
class CMilSlaveHandleTable;

class CMilInteractionTrackerDuce : public CMilSlaveResource
{
public:
    explicit CMilInteractionTrackerDuce(CComposition *pComposition);
    ~CMilInteractionTrackerDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetCallbackId(IMilServerChannel *pChannel, const MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID *pCmd);
    HRESULT ProcessSetCallbackMask(const MILCMD_INTERACTIONTRACKER_SETCALLBACKMASK *pCmd);
    HRESULT ProcessSetRequestedPosition(const MILCMD_INTERACTIONTRACKER_REQUESTPOSITION *pCmd);
    HRESULT ProcessSetRequestedDeltaPosition(const MILCMD_INTERACTIONTRACKER_REQUESTPOSITION *pCmd);
    HRESULT ProcessSetRequestedScale(const MILCMD_INTERACTIONTRACKER_REQUESTSCALE *pCmd);
    HRESULT ProcessSetRequestedPositionAnimation(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_INTERACTIONTRACKER_REQUESTANIMATION *pCmd);
    HRESULT ProcessSetRequestedScaleAnimation(CMilSlaveHandleTable *pTable,
                                              const MILCMD_INTERACTIONTRACKER_REQUESTANIMATION *pCmd);
    HRESULT ProcessApplyPositionImpulse(const MILCMD_INTERACTIONTRACKER_POSITIONIMPULSE *pCmd);
    HRESULT ProcessApplyScaleImpulse(const MILCMD_INTERACTIONTRACKER_REQUESTSCALE *pCmd);
    HRESULT ProcessApplyPositionShift(CMilSlaveHandleTable *pTable,
                                      const MILCMD_INTERACTIONTRACKER_APPLYPOSITIONSHIFT *pCmd, const void *pvData,
                                      UINT cbData);
    HRESULT ProcessSetDecayRates(const MILCMD_INTERACTIONTRACKER_SETDECAYRATES *pCmd);
    HRESULT ProcessSetInertiaModifiers(CMilSlaveHandleTable *pTable,
                                       const MILCMD_INTERACTIONTRACKER_SETINERTIAMODIFIERS *pCmd, const void *pvData,
                                       UINT cbData);
    HRESULT ProcessSetInertiaCenterPoint(CMilSlaveHandleTable *pTable, UINT axis,
                                         const MILCMD_INTERACTIONTRACKER_SETCENTERPOINT *pCmd);
    HRESULT ProcessDwmStarted(const MILCMD_INTERACTIONTRACKER_DWMSTARTED *pCmd);
    HRESULT ProcessDwmRestartCompleted();
    HRESULT ProcessSetBinding(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTIONTRACKER_SETBINDING *pCmd);

    HRESULT ProcessSetSources(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTIONTRACKER_SETSOURCES *pCmd,
                              const void *pvData, UINT cbData);

    // MilProperties: CInteractionTracker::SetProperty (0x1801CC060), GetProperty (0x1801C9620).
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    // Before the expressions: what the user did since the last frame moves the trackers. false: nothing.
    static bool TakeAllInput(CComposition *pComposition);
    // The inertia's values for the frame, once: when an expression reads the tracker, or in UpdateAll.
    void CalculateInertia(CMilExpressionValueStack *pStack, UINT64 frame);
    // What moves the trackers it is bound to, for an expression that reads it.
    void CalculateBound(CMilExpressionValueStack *pStack, UINT64 frame);
    // After the expressions: every tracker's inertia, its end, the limits and the messages.
    static void UpdateAll(CComposition *pComposition);

    typedef MilInteractionTrackerState State;

    CComposition *m_pComposition;               // no reference
    CMilInteractionTrackerDuce *m_pNext;        // CComposition::m_pTrackers
    CMilNotifier m_notifier;
    State::Enum m_state;
    float m_rgPosition[2];
    float m_scale;
    // What an expression reads: CompleteFrame's limits do not reach it until the next change.
    float m_rgShownPosition[2], m_shownScale;
    float m_rgMinPosition[2], m_rgMaxPosition[2];
    float m_minScale, m_maxScale;

private:
    enum Target { Position, Scale, TargetCount };
    enum InertiaReason { OutOfBounds, Impulse, Contact };
    // InertiaModifierAxis; Position2D: the position's as a vector2.
    enum { ModifierX, ModifierY, ModifierScale, ModifierPosition2D, ModifierCount };
    struct Modifier
    {
        CMilConditionalExpressionDuce *pCondition;      // a reference
        DynArray<UINT, 0> kinds;                        // MilInertiaModifierKind of each condition
    };
    struct StateChange
    {
        State::Enum state;
        float rgPosition[2];
        float scale;
        bool fFromBinding;
    };
    // Who changes a tracker: itself, which the trackers bound to it follow, or one that it follows.
    enum Source { Own, Binding };
    struct BoundTracker
    {
        CMilInteractionTrackerDuce *p;      // no reference: a tracker removes itself from the others'
        UINT axes;                          // MILCMD_INTERACTIONTRACKER_SETBINDING's
    };
    // A user's input: 19041's InteractionSourceManager.
    struct InputSource
    {
        CMilInteractionSourceDuce *pSource;     // references
        CMilInteractionDuce *pInteraction;
    };
    enum { AxisX = 1, AxisY = 2, AxisScale = 4, AnyAxis = 7 };
    typedef DynArray<CMilInteractionTrackerDuce *, 0> Group;

    void SetState(State::Enum state, Source source = Own);
    void AddStateChange(State::Enum state);
    void AddInertiaStateChange(Source source = Own);
    void SetPosition(float x, float y, Source source = Own);
    void SetScale(float scale, Source source = Own);

    // Bindings.
    bool IsBound() const { return m_bound.GetCount() != 0; }
    bool IsFollower() const { return IsBound() && !m_fLeads; }
    CMilInteractionTrackerDuce *GetGroup(UINT axes, Group *pGroup);
    UINT *FindBinding(CMilInteractionTrackerDuce *p);
    void Unbind(CMilInteractionTrackerDuce *p);
    void MarkFromBinding();
    void Follow(State::Enum state, bool fFromBinding);
    void Demote(bool fFinalValue);
    void MoveBound(float x, float y, bool fForceValues);
    void ScaleBound(float scale, bool fForceValues);
    void SetBoundState(State::Enum state);
    void TakeStateOf(CMilInteractionTrackerDuce *pOther);
    static void TakeValuesOf(CMilInteractionTrackerDuce *pFrom, Group &group, UINT axis);
    void SynchronizeBound(UINT axes);
    void UpdateBoundInertiaValues();
    static void IdleWhenDisconnected(CMilInteractionTrackerDuce *pA, CMilInteractionTrackerDuce *pB);

    // Input.
    void ReleaseSources();
    // One tracker that a contact, or a wheel, over nested visuals may move; the innermost is the first.
    struct Level
    {
        CMilInteractionDuce *pInteraction;
        CMilInteractionSourceDuce *pSource;
        CMilInteractionTrackerDuce *pTracker;
        InteractionInput::Transform transform;
    };
    static const UINT c_maxLevels = 8;
    static bool FindLevel(CMilInteractionDuce *pInteraction, const float *pCenter, Level *pLevel);
    static void ShareWheel(CMilInteractionDuce *pInteraction, const InteractionInput::Motion &motion,
                           CMilExpressionValueStack *pStack, UINT64 frame);
    static void ShareContact(CMilInteractionDuce *pInteraction, const InteractionInput::Motion &motion,
                             CMilExpressionValueStack *pStack, UINT64 frame);
    void TransitionToContact(CMilInteractionSourceDuce *pSource);
    void MoveByContact(CMilExpressionValueStack *pStack, UINT64 frame, const bool *prgfStop, float *pRest);
    void ScrollBy(const float *pDelta, float scale, const float *pCenter, CMilExpressionValueStack *pStack, UINT64 frame);
    HRESULT SelectScrollEnd(TrackerMotion::Axis axis, CMilExpressionValueStack *pStack, UINT64 frame);

    void SetMinPosition(const float *pValue);
    void SetMaxPosition(const float *pValue);
    void SetMinScale(float scale);
    void SetMaxScale(float scale);
    void ClampPosition(bool fX, bool fY);
    void ClampScale();
    bool IsOutOfBounds() const;
    bool HasImpulse() const;
    float GetValue(TrackerMotion::Axis axis) const;
    float GetLimit(TrackerMotion::Axis axis, bool fMax) const;
    TrackerMotion::ScaleContext GetScaleContext(TrackerMotion::Axis axis) const;

    bool RequestPosition(float x, float y, UINT clamping, UINT update);
    HRESULT RequestAnimation(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTIONTRACKER_REQUESTANIMATION *pCmd,
                             Target target);
    void TakeRequest(int requestId, bool fTaken);
    bool TransitionToInertia(InertiaReason reason);
    void TransitionToIdle();
    void StopAnimation(Target target, bool fFinalValue = false);
    void StopInertia();
    void EndAnimations();
    void ReleaseModifierAnimations();
    void SetRange(TrackerMotion::Axis axis);
    void StartMotion(TrackerMotion::Axis axis);
    HRESULT SelectModifier(TrackerMotion::Axis axis, CMilExpressionValueStack *pStack, UINT64 frame);
    void UpdateCenterPoint(CMilExpressionValueStack *pStack, UINT64 frame);
    void CheckForIdle();
    void CompleteFrame();
    bool TakeChange();

    void CalculateInertiaValues(MilInteractionTrackerValues *pValues) const;
    void SendStateChanges(UINT c);
    bool SendValuesChanged(const float *pPosition, float scale, bool fForce);
    void Send(UINT callback, int requestId, const MilInteractionTrackerValues *pValues, bool fFromBinding = false) const;
    void SendCallbacks();
    void SetCounted(bool fCounted);

    float m_rgPositionDecay[2], m_scaleDecay;   // the part of the velocity left after a second
    float m_rgScaleCenter[2];
    float m_rgInertiaCenter[2];
    float m_rgImpulseCenter[2];
    Modifier m_rgModifiers[ModifierCount];
    CMilConditionalExpressionDuce *m_rgpCenterPoints[2];    // references
    CMilBaseExpressionDuce *m_rgpAnimations[TargetCount];   // references: the application's, that play

    bool m_fMotions;                            // the inertia's are there
    TrackerMotion m_rgMotions[TrackerMotion::AxisCount];
    bool m_rgfRestart[TrackerMotion::AxisCount];
    UINT64 m_rgqpcStart[TrackerMotion::AxisCount];
    CMilNaturalAnimationDuce *m_rgpNatural[TrackerMotion::AxisCount];   // references: modifiers'
    bool m_rgfSelect[TrackerMotion::AxisCount];
    bool m_rgfResetVelocity[2];                 // a scale's impulse stops the position
    UINT64 m_inertiaFrame;                      // CalculateInertia's last

    UINT m_callbackMask;
    int m_requestId;                            // the greatest one taken since the last contact
    DynArray<StateChange, 0> m_changes;
    State::Enum m_sentState;
    float m_rgSentPosition[2];
    float m_sentScale;
    MilInteractionTrackerValues m_lastInertia;  // of an inertia that ended before its message was sent
    bool m_fValuesChanged;
    bool m_fForceValues;
    bool m_fImpulse;                            // an impulse is being applied
    bool m_fRestarting;                         // no limits until the application is back
    bool m_fQuietAnimation;                     // no message of the custom animation's state
    bool m_fHoldIdle;                           // the idle state's message waits for the next frame (0x80)
    bool m_fPositionSet;                        // the position was set while the scale's animation plays
    bool m_fUnclamped;
    bool m_fCounted;
    bool m_fLeads;                              // the ones bound to it follow it
    DynArray<BoundTracker, 0> m_bound;          // each has this one in its own
    DynArray<InputSource, 0> m_sources;
    CMilInteractionSourceDuce *m_pContact;      // the one whose contact moves it, of m_sources
    bool m_fContactStays;                       // it is still down, this frame
    struct Settled
    {
        State::Enum state;
        float rgPosition[2], rgShownPosition[2];
        float scale, shownScale;
    } m_settled;                                // TakeChange's last
};
