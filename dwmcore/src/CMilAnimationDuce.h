#pragma once

// docs/CMilAnimationDuce.md: OpenDWM's animation (type 0x4F08, commands 0x4F12-0x4F19), 10240's CAnimation with its
// CAnimationInterpolator and CSharedSectionAnimationPrimitiveBuffer: a value over time, made of primitives (cubic and
// sinusoidal segments, repeats, ends) a shared section holds, set into the properties of the resources it is bound to
// every frame the composition composes. A base animation (0x4F21, its bindings). Not in the original.

#include "CMilBaseAnimationDuce.h"

class CMilAnimationTriggerDuce;
class CMilSharedSectionDuce;
class IMilServerChannel;

class CMilAnimationDuce : public CMilBaseAnimationDuce
{
public:
    explicit CMilAnimationDuce(CComposition *pComposition);
    ~CMilAnimationDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetBeginTime(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETBEGINTIME *pCmd);
    HRESULT ProcessSetPrimitives(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETPRIMITIVES *pCmd);
    HRESULT ProcessSetHandoff(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETHANDOFF *pCmd);
    HRESULT ProcessSetPaused(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETPAUSED *pCmd);
    HRESULT ProcessSetSeek(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETSEEK *pCmd);
    HRESULT ProcessSetInstance(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETINSTANCE *pCmd);
    // The notifications go to the channel the command came on.
    HRESULT ProcessSetCallbackId(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                 const MILCMD_ANIMATION_SETCALLBACKID *pCmd);
    HRESULT ProcessAddTimeEvents(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_ADDTIMEEVENTS *pCmd,
                                 const void *pvData, UINT cbData);
    HRESULT ProcessClearTimeEvents(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_CLEARTIMEEVENTS *pCmd);
    HRESULT ProcessSetTrigger(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETTRIGGER *pCmd);

    // The value at the frame's time into every bound property.
    void UpdateAnimateValues() override;
    bool IsAnimate() const override;

    // Its trigger fired (CMilAnimationTriggerDuce::ProcessTrigger): with primitives, it begins at that time and runs.
    void OnTrigger(UINT64 qpcTime);

    enum Flags : BYTE
    {
        Evaluated = 0x01,       // a frame computed it
        Ended = 0x02,           // its bindings are gone; it is not registered
        AtEnd = 0x04,           // its last value was an end's
        Instance = 0x08,        // it does not end at its end (SETINSTANCE)
        Paused = 0x10,
        SourcePaused = 0x20,    // the handoff source was paused at its reference time
        HandoffSent = 0x40,     // the handoff value went to the application
    };

protected:
    bool HasEnded() const override;

private:
    void EndAnimation();

    // The primitives in the shared section's view; nullptr when it does not hold them all.
    const MilAnimationPrimitive *GetPrimitives(UINT *pcPrimitives) const;
    // The interpolator: the value at the animation's time t, without and with the handoff.
    bool GetInterpolatedValue(INT64 t, float *pValue, bool *pfEnd);
    bool GetAnimationValue(INT64 t, float *pValue, bool *pfEnd);
    bool GetHandoffData(UINT *pType, float *pValue, UINT64 *pDuration);
    bool EnsureHandoffCachedData(float value, UINT64 duration);
    bool GetAdjustedHandoffValue(INT64 t, float value, UINT type, float handoffValue, UINT64 duration, float *pValue);
    double TimeInSeconds(INT64 ticks) const;
    void SendTimeEvents(INT64 t);

public:
    BYTE m_flags;                           // Flags
    bool m_fHasPrimitives;                  // SETPRIMITIVES came (10240: a primitive buffer exists)
    CMilAnimationTriggerDuce *m_pTrigger;   // a reference, or nullptr; the animation is in its list
    bool m_fInHandoff;                      // resolving its handoff (a cycle of sources yields no value)
    CMilSharedSectionDuce *m_pSection;      // a reference, or nullptr
    UINT m_cbPrimitives;
    UINT m_ibPrimitives;
    UINT64 m_qpcBegin;                      // nothing is set before it
    UINT64 m_qpcReference;                  // the animation's time is m_offset at this QPC time (unless paused)
    INT64 m_offset;
    // The handoff (SETHANDOFF).
    UINT m_handoffType;                     // MilAnimationHandoff
    UINT64 m_handoffDuration;
    CMilAnimationDuce *m_pHandoffSource;    // a reference until its value at m_qpcBegin is known, or nullptr
    float m_handoffValue;
    INT64 m_sourceOffset;
    UINT64 m_qpcSourceReference;
    // The interpolator's state (10240's CAnimationInterpolator): the primitive of the last value, and the handoff's
    // cached values (the curve's start moved by m_handoffDelta; the end m_handoffEnd, the blend ratio).
    UINT m_iCurrent;                        // UINT_MAX: none
    float m_handoffDelta;
    float m_handoffEnd;
    float m_handoffRatio;
    BYTE m_handoffFlags;                    // 1 the ratio is valid, 2 cached
    // The application's notifications (10240 +136 .. +168, +280): to m_callbackId through m_pChannel, the time events
    // in order from m_iNextTimeEvent.
    IMilServerChannel *m_pChannel;          // a reference, or nullptr
    UINT m_callbackId;                      // 0: none
    DynArray<MilAnimationTimeEvent, 0> m_timeEvents;
    UINT m_iNextTimeEvent;
};
