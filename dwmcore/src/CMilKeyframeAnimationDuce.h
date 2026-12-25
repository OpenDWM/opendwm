#pragma once

// docs/CMilKeyframeAnimationDuce.md: OpenDWM's keyframe animation (type 0x4F28, commands 0x4F54-0x4F56, 0x4F76-0x4F78,
// 0x4F84-0x4F86), 10240's and 19041's CKeyframeAnimation: a base expression whose value comes from keyframes over time (CMilKeyframeSequence), constants or
// other expressions' values, played, paused and stopped by its application. Not in the original.

#include "CMilBaseExpressionDuce.h"
#include "DynArray.h"

class CMilKeyframeSequence;

class CMilKeyframeAnimationDuce : public CMilBaseExpressionDuce
{
public:
    explicit CMilKeyframeAnimationDuce(CComposition *pComposition);
    ~CMilKeyframeAnimationDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    // The last keyframe's value, when it is a constant.
    bool GetFinalValue(float *pValue, UINT cValue) const;

    HRESULT ProcessSetKeyframeData(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                   const MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA *pCmd);
    HRESULT ProcessSetKeyframeData19041(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                        const MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 *pCmd);
    HRESULT ProcessAddExpressionResources(CMilSlaveHandleTable *pTable,
                                          const MILCMD_KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES *pCmd,
                                          const void *pvData, UINT cbData);
    HRESULT ProcessUpdatePlaybackState(const MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE *pCmd);
    HRESULT ProcessSetPlaybackRate(const MILCMD_KEYFRAMEANIMATION_SETFLOAT *pCmd);
    HRESULT ProcessSetProgress(const MILCMD_KEYFRAMEANIMATION_SETFLOAT *pCmd);
    HRESULT ProcessSetPathData(CMilSlaveHandleTable *pTable, const MILCMD_KEYFRAMEANIMATION_SETPATHDATA *pCmd,
                               const void *pvData, UINT cbData);
    HRESULT ProcessSetProgressBehavior(const MILCMD_KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR *pCmd);
    HRESULT ProcessSetSeekState(const MILCMD_KEYFRAMEANIMATION_SETSEEKSTATE *pCmd);
    HRESULT ProcessSetBindingBroken(const MILCMD_BASEEXPRESSION_SETBINDINGBROKEN *pCmd) override;
    // KeyframeProgress, its driver's value, and its controller's rate and progress (MilProperties).
    HRESULT SetProperty(UINT property, float value);
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    // What its keyframe engine calls (10240's IKeyframeAnimationOwner, +0x88): a MilExpressionEvent of the engine
    // (1 completed, 2 stopped, 4 started); keyframe expression i's value as up to 4 floats (zeros when it has none);
    // the engine's value onto the stack of the computation.
    HRESULT OnAnimationEvent(UINT event);
    HRESULT ProcessInnerExpression(UINT i, float *pValue);
    void GetStartingValue(float *pValue) const;
    HRESULT PushValue(UINT type, const float *pValue);

protected:
    HRESULT CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle) override;
    HRESULT SetOutputValue(const CMilExpressionValue &value) override;      // a path to a path geometry

private:
    HRESULT ApplyPlaybackStateChanges(CMilExpressionValueStack *pStack);
    HRESULT ProcessExpressionKeyFrames();
    HRESULT SampleStartingValue();
    CMilNode *GetPathTarget() const;
    HRESULT AddPath(const BYTE *pb, UINT cb);
    HRESULT ApplyStop(CMilExpressionValueStack *pStack);
    bool IsDriverAtEnd() const;
    // 10240's Components::Animations::TimeDelta::ToMilliseconds (0x180153B50): rounded half away from zero.
    int ToMilliseconds(INT64 ticks) const;

public:
    struct Path
    {
        BYTE *pb;                           // process heap
        UINT cb;
    };

    CMilKeyframeSequence *m_pAnimation;     // (+0xD8) from SETKEYFRAMEDATA; 10240 also keeps its section (+0x90)
    DynArray<CMilBaseExpressionDuce *, 0> m_expressions;   // references (+0xA8)
    UINT64 m_qpcBegin;                      // (+0xE0)
    UINT64 m_qpcLast;                       // (+0xE8) the time the engine has had
    UINT64 m_lastFrame;                     // the pass that gave it, or ~0
    CMilExpressionValueStack *m_pStack;     // (+0xF0) during a computation
    UINT m_playback;                        // (+0xFC) MilKeyframePlayback applied
    UINT m_pendingPlayback;                 // (+0x100) the application's, applied at the next computation
    bool m_fExpressionKeyframesPending;     // (+0x104 bit 1) keyframe expressions to compute once it starts
    float m_rgStartingValue[4];             // 19041: the target's when it started; of a path animation, a path's index
    float m_playbackRate;                   // 19041 playback rate (default 1.0)
    HMIL_RESOURCE m_hDriver;                // 19041 (+0x1A0): the DComp animation whose value is the progress, or 0. By
                                            // handle: its binding holds a reference to this one
    float m_driverProgress;                 // (+0x20C) 0..1
    DynArray<Path, 0> m_paths;              // 19041 (+0x1B0): what a path animation's keyframes name; then its start's
    UINT m_iStartingPath;                   // of the last, or ~0
    UINT m_delayBehavior;                   // 19041 (+0x218) MilKeyframeDelayBehavior
    bool m_fProgressWithDelay;              // 19041 (+0x1F8)
    float m_progress;                       // 19041 (+0x1F4) the controller's, sought when m_fSeekProgress
    INT64 m_seekPosition;                   // 19041 (+0x1E8) 100 ns, at m_qpcSeek (+0x1E0), when m_fSeekTime
    UINT64 m_qpcSeek;
    bool m_fSeekProgress;
    bool m_fSeekTime;
    bool m_fShowNow;                        // a seek's value shows even in the delay
    bool m_fQuiet;                          // a paused one played for a sought value: its application is not told
};
