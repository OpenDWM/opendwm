// docs/CMilKeyframeAnimationDuce.md (OpenDWM; 10240's CKeyframeAnimation)

#include "CMilKeyframeAnimationDuce.h"

#include "CComposition.h"
#include "CMilAnimationDuce.h"
#include "CMilExpressionManager.h"
#include "CMilExpressionValueStack.h"
#include "CMilKeyframeSequence.h"
#include "CMilNode.h"
#include "CMilSharedSectionDuce.h"
#include "CMilSlaveHandleTable.h"
#include "Instrumentation.h"
#include "WPF.h"

#include <string.h>

namespace
{
namespace E = MilExpressionType;
namespace Playback = MilKeyframePlayback;

// Between 0 and 1 (a NaN to 0).
float ClampUnit(float x)
{
    if (!(x >= 0.0f))
        return 0.0f;
    return x > 1.0f ? 1.0f : x;
}

// CKeyframeAnimation::ProcessSetKeyframeData's clamp of a Bezier curve's x.
void ClampBezier(float *rgBezier)
{
    rgBezier[0] = ClampUnit(rgBezier[0]);
    rgBezier[2] = ClampUnit(rgBezier[2]);
}

// 19041's CKeyframeAnimation::DetermineCoordinateSpace (0x1800AC8EC); ~0 for a colour space there is not.
UINT GetSpace(UINT kind, UINT colorSpace)
{
    static const UINT c_rgColorSpaces[] = {KeyframeInterpolation::Hsl, KeyframeInterpolation::Hsl,
                                           KeyframeInterpolation::Linear, KeyframeInterpolation::HslLinear,
                                           KeyframeInterpolation::RgbLinear};
    switch (kind)
    {
    case MilExpressionKind::Boolean: return KeyframeInterpolation::Discrete;
    case MilExpressionKind::Quaternion: return KeyframeInterpolation::Spherical;
    case MilExpressionKind::Path: return KeyframeInterpolation::Path;
    case MilExpressionKind::Color: return colorSpace < ARRAYSIZE(c_rgColorSpaces) ? c_rgColorSpaces[colorSpace] : ~0u;
    default: return KeyframeInterpolation::Linear;
    }
}
}

// 10240's CKeyframeAnimation::CKeyframeAnimation (0x180110714).
CMilKeyframeAnimationDuce::CMilKeyframeAnimationDuce(CComposition *pComposition)
    : CMilBaseExpressionDuce(pComposition), m_pAnimation(nullptr), m_qpcBegin(0), m_qpcLast(0), m_lastFrame(~0ull), m_pStack(nullptr),
      m_playback(Playback::Stop), m_pendingPlayback(Playback::Stop),
      m_fExpressionKeyframesPending(false), m_playbackRate(1.0f), m_hDriver(0), m_driverProgress(0.0f),
      m_iStartingPath(~0u), m_delayBehavior(MilKeyframeDelayBehavior::InitialValue), m_fProgressWithDelay(false),
      m_progress(0.0f), m_seekPosition(0), m_qpcSeek(0), m_fSeekProgress(false), m_fSeekTime(false), m_fShowNow(false),
      m_fQuiet(false)
{
    memset(m_rgStartingValue, 0, sizeof(m_rgStartingValue));
}

// 10240's CKeyframeAnimation::~CKeyframeAnimation (0x18011079C). 10240's AnDestroyAnimation resets the engine, whose
// stop no one hears then (the expression has no references left); ours just frees it.
CMilKeyframeAnimationDuce::~CMilKeyframeAnimationDuce()
{
    for (UINT i = 0; i < m_expressions.GetCount(); ++i)
        m_expressions[i]->Release();
    for (UINT i = 0; i < m_paths.GetCount(); ++i)
        WPF::g_pProcessHeap->Free(m_paths[i].pb);
    delete m_pAnimation;
}

// 10240's CKeyframeAnimation::IsOfType (0x180110D90): types 89, 91 and 92.
bool CMilKeyframeAnimationDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_KEYFRAMEANIMATION || CMilBaseExpressionDuce::IsOfType(type);
}

// 19041's CKeyframeAnimation::GetLastKeyframeValue and KeyframeValue::GetValue, as
// CInteractionTrackerBindingManager::SetCustomAnimationFinalValue (0x1801CFD04) uses them.
bool CMilKeyframeAnimationDuce::GetFinalValue(float *pValue, UINT cValue) const
{
    const UINT c = m_pAnimation ? m_pAnimation->m_keyframes.GetCount() : 0;
    if (!c || m_pAnimation->m_keyframes[c - 1].fExpression || m_pAnimation->m_keyframes[c - 1].fStartingValue)
        return false;
    for (UINT i = 0; i < cValue; ++i)
        pValue[i] = static_cast<float>(m_pAnimation->m_keyframes[c - 1].rgValue[i]);
    return true;
}

int CMilKeyframeAnimationDuce::ToMilliseconds(INT64 ticks) const
{
    if (ticks == 0x7FFFFFFFFFFFFFFF)
        return 0x7FFFFFFF;
    INT64 us = static_cast<INT64>(static_cast<UINT64>(ticks) * 1000000) / m_pComposition->m_qpcFrequency.QuadPart;
    return static_cast<int>((us + (us < 0 ? -500 : 500)) / 1000);
}

// 10240's CKeyframeAnimation::ProcessSetKeyframeData (0x180111270): once. The keyframes (MilKeyframe) are read from the
// section at once: their time to the millisecond, their value (a constant of the animation's type, or keyframe
// expression i's), their interpolation from the keyframe before (linear, or a cubic Bezier curve whose x are clamped to
// [0, 1]). A failure after the engine is made frees it.
HRESULT CMilKeyframeAnimationDuce::ProcessSetKeyframeData(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                          const MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA *pCmd)
{
    if (m_pAnimation || !pCmd->hSection || !pCmd->cKeyframes)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44521);
    CMilSharedSectionDuce *pSection =
        static_cast<CMilSharedSectionDuce *>(pTable->GetResource(pCmd->hSection, TYPE_SHAREDSECTION));
    if (!pSection || pCmd->cbKeyframes < 48ull * pCmd->cKeyframes)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44522);
    UINT valueType = pCmd->valueType;
    if (valueType != E::Scalar && valueType != E::Vector2 && valueType != E::Vector3 && valueType != E::Vector4)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44523);
    m_outputType = valueType;
    HRESULT hr = SetChannel(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 44524);

    CMilKeyframeSequence *pAnimation = HeapNew<CMilKeyframeSequence>(this, valueType);
    if (!pAnimation)
        return TraceHR(E_OUTOFMEMORY, 44525);
    hr = pAnimation->SetKeyframeCount(pCmd->cKeyframes);
    const BYTE *pbKeyframes = SUCCEEDED(hr) ? pSection->Resolve(pCmd->ibKeyframes, pCmd->cbKeyframes) : nullptr;
    if (SUCCEEDED(hr) && !pbKeyframes)
        hr = TraceHR(E_OUTOFMEMORY, 44526);
    for (UINT i = 0; SUCCEEDED(hr) && i < pCmd->cKeyframes; ++i)
    {
        MilKeyframe keyframe;
        memcpy(&keyframe, pbKeyframes + i * sizeof(MilKeyframe), sizeof(keyframe));
        pAnimation->SetKeyframeTime(i, keyframe.time);
        if (keyframe.valueKind >= MilKeyframeValueKind::Scalar && keyframe.valueKind <= MilKeyframeValueKind::Vector4)
        {
            pAnimation->SetConstant(i, keyframe.rgf, keyframe.valueKind);
        }
        else if (keyframe.valueKind == MilKeyframeValueKind::Expression)
        {
            UINT iExpression;
            memcpy(&iExpression, &keyframe.rgf[0], sizeof(iExpression));
            pAnimation->SetExpression(i, iExpression);
        }
        else
        {
            hr = TraceHR(UCEERR_MALFORMEDPACKET, 44527);
            break;
        }
        // 10240 compares the interpolation as a float: -0.0 is linear too.
        float interpolation;
        memcpy(&interpolation, &keyframe.interpolation, sizeof(interpolation));
        ClampBezier(keyframe.rgBezier);
        if (interpolation == 0.0f)
            pAnimation->SetInterpolation(i, MilKeyframeInterpolation::Linear, keyframe.rgBezier);
        else if (keyframe.interpolation == MilKeyframeInterpolation::CubicBezier)
            pAnimation->SetInterpolation(i, MilKeyframeInterpolation::CubicBezier, keyframe.rgBezier);
        else
            hr = TraceHR(UCEERR_MALFORMEDPACKET, 44528);
    }
    if (SUCCEEDED(hr))
    {
        if (pCmd->iterations)
            pAnimation->SetIterations(pCmd->iterations);
        if (pCmd->delay > 0.0f)
            hr = pAnimation->SetInitialDelay(pCmd->delay);
    }
    if (SUCCEEDED(hr) && pCmd->stopBehavior > MilKeyframeStopBehavior::SetToFinalValue)
        hr = TraceHR(UCEERR_MALFORMEDPACKET, 44529);
    if (FAILED(hr))
    {
        delete pAnimation;
        return hr;
    }
    pAnimation->SetStopBehavior(pCmd->stopBehavior);
    m_pAnimation = pAnimation;
    m_qpcBegin = 0;
    m_qpcLast = 0;
    m_lastFrame = ~0ull;
    m_playback = Playback::Stop;
    m_pendingPlayback = Playback::Stop;
    return S_OK;
}

// 19041 CKeyframeAnimation::ProcessSetKeyframeData (0x1800A9F64) + SetKeyFrameData (0x1800AA9C8) + AddKeyframeData
// (0x1800AAB28): uses m_outputType set by BASEEXPRESSION_SETTARGET, 48-byte KeyframeData records (valueKind 1 constant,
// 2 expression, 3 starting value; interpolation a MilKeyframeInterpolation). A boolean's constant is 0 or 1; a path
// animation's, the index of a path of SETPATHDATA.
HRESULT CMilKeyframeAnimationDuce::ProcessSetKeyframeData19041(
    IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
    const MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 *pCmd)
{
    if (m_pAnimation || !pCmd->hSection || !pCmd->cKeyframes)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44550);
    CMilSharedSectionDuce *pSection =
        static_cast<CMilSharedSectionDuce *>(pTable->GetResource(pCmd->hSection, TYPE_SHAREDSECTION));
    if (!pSection || pCmd->cbKeyframes < 48ull * pCmd->cKeyframes)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44551);
    UINT valueType = m_outputType ? m_outputType : E::Scalar;
    if (valueType != E::Scalar && valueType != E::Vector2 && valueType != E::Vector3 && valueType != E::Vector4)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44552);
    if (pCmd->hDriver &&
        (!pTable->GetResource(pCmd->hDriver, TYPE_ANIMATION) || pCmd->direction != MilKeyframeDirection::Driven))
        return TraceHR(UCEERR_MALFORMEDPACKET, 44558);
    const UINT space = GetSpace(m_outputKind, pCmd->colorSpace);
    if (space == ~0u || pCmd->direction > MilKeyframeDirection::Driven ||
        pCmd->delayBehavior > MilKeyframeDelayBehavior::InitialValue)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44869);
    m_outputType = valueType;
    HRESULT hr = SetChannel(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 44553);

    CMilKeyframeSequence *pAnimation = HeapNew<CMilKeyframeSequence>(this, valueType);
    if (!pAnimation)
        return TraceHR(E_OUTOFMEMORY, 44554);
    hr = pAnimation->SetKeyframeCount(pCmd->cKeyframes);
    const BYTE *pbKeyframes = SUCCEEDED(hr) ? pSection->Resolve(pCmd->ibKeyframes, pCmd->cbKeyframes) : nullptr;
    if (SUCCEEDED(hr) && !pbKeyframes)
        hr = TraceHR(E_OUTOFMEMORY, 44555);
    const UINT cChannels = GetExpressionTypeChannelCount(valueType);
    float prevTime = 0.0f;
    for (UINT i = 0; SUCCEEDED(hr) && i < pCmd->cKeyframes; ++i)
    {
        MilKeyframe keyframe;
        memcpy(&keyframe, pbKeyframes + i * sizeof(keyframe), sizeof(keyframe));
        float t = i == 0 ? 0.0f : (keyframe.time > prevTime + 0.001f ? keyframe.time : prevTime + 0.001f);
        prevTime = t;
        pAnimation->SetKeyframeTime(i, t);
        if (keyframe.valueKind == 1)
        {
            if (m_outputKind == MilExpressionKind::Path)
            {
                UINT iPath;
                memcpy(&iPath, &keyframe.rgf[0], sizeof(iPath));
                if (iPath >= m_paths.GetCount())
                {
                    hr = TraceHR(UCEERR_MALFORMEDPACKET, 44870);
                    break;
                }
                keyframe.rgf[0] = static_cast<float>(iPath);
            }
            else if (m_outputKind == MilExpressionKind::Boolean)
            {
                keyframe.rgf[0] = keyframe.rgf[0] != 0.0f ? 1.0f : 0.0f;
            }
            pAnimation->SetConstant(i, keyframe.rgf, cChannels);
        }
        else if (keyframe.valueKind == 2)
        {
            UINT iExpression;
            memcpy(&iExpression, &keyframe.rgf[0], sizeof(iExpression));
            pAnimation->SetExpression(i, iExpression);
        }
        else if (keyframe.valueKind == 3)
        {
            pAnimation->SetStartingValue(i);
        }
        else
        {
            hr = TraceHR(UCEERR_MALFORMEDPACKET, 44556);
            break;
        }
        if (keyframe.interpolation == MilKeyframeInterpolation::CubicBezier)
            ClampBezier(keyframe.rgBezier);
        if (!pAnimation->SetInterpolation(i, keyframe.interpolation, keyframe.rgBezier))
            hr = TraceHR(UCEERR_MALFORMEDPACKET, 44871);
    }
    if (SUCCEEDED(hr))
    {
        if (pCmd->direction != MilKeyframeDirection::Driven)
            pAnimation->SetIterationCount(pCmd->iterationCount);
        pAnimation->SetDirection(pCmd->direction);
        pAnimation->SetSpace(space);
        pAnimation->SetBackward(m_playbackRate < 0.0f);
        if (pCmd->delay > 0.0f)
            hr = pAnimation->SetInitialDelay(pCmd->delay);
    }
    if (SUCCEEDED(hr) && pCmd->stopBehavior > MilKeyframeStopBehavior::SetToFinalValue)
        hr = TraceHR(UCEERR_MALFORMEDPACKET, 44557);
    if (FAILED(hr))
    {
        delete pAnimation;
        return hr;
    }
    pAnimation->SetStopBehavior(pCmd->stopBehavior);
    m_delayBehavior = pCmd->delayBehavior;
    m_hDriver = pCmd->hDriver;
    m_pAnimation = pAnimation;
    m_qpcBegin = 0;
    m_qpcLast = 0;
    m_lastFrame = ~0ull;
    m_playback = Playback::Stop;
    m_pendingPlayback = Playback::Stop;
    return S_OK;
}

HRESULT CMilKeyframeAnimationDuce::ProcessSetPlaybackRate(const MILCMD_KEYFRAMEANIMATION_SETFLOAT *pCmd)
{
    return SetProperty(MilAnimatedProperty::KeyframePlaybackRate, pCmd->value);
}

HRESULT CMilKeyframeAnimationDuce::ProcessSetProgress(const MILCMD_KEYFRAMEANIMATION_SETFLOAT *pCmd)
{
    m_progress = ClampUnit(pCmd->value);
    m_fSeekProgress = true;
    return S_OK;
}

HRESULT CMilKeyframeAnimationDuce::ProcessSetProgressBehavior(const MILCMD_KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR *pCmd)
{
    m_fProgressWithDelay = pCmd->fWithDelay == 1;
    return S_OK;
}

// 19041 CKeyframeAnimation::ProcessSetSeekState (0x1800D32CC): applied at the next computation.
HRESULT CMilKeyframeAnimationDuce::ProcessSetSeekState(const MILCMD_KEYFRAMEANIMATION_SETSEEKSTATE *pCmd)
{
    if (!m_pAnimation)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44872);
    m_qpcSeek = pCmd->fNow ? m_pComposition->GetFrameTime() : pCmd->qpc;
    m_seekPosition = pCmd->position;
    m_fSeekTime = true;
    return S_OK;
}

HRESULT CMilKeyframeAnimationDuce::AddPath(const BYTE *pb, UINT cb)
{
    HRESULT hr = S_OK;
    Path path = {nullptr, cb};
    IFC(WPF::HrMalloc(0, 1, cb, &path.pb), 44873);
    memcpy(path.pb, pb, cb);
    IFC(m_paths.Add(path), 44874);
    path.pb = nullptr;
Cleanup:
    if (path.pb)
        WPF::g_pProcessHeap->Free(path.pb);
    return hr;
}

// 19041 CKeyframeAnimation::ProcessSetPathData (0x1801D1410).
HRESULT CMilKeyframeAnimationDuce::ProcessSetPathData(CMilSlaveHandleTable *pTable,
                                                      const MILCMD_KEYFRAMEANIMATION_SETPATHDATA *pCmd,
                                                      const void *pvData, UINT cbData)
{
    const UINT c = cbData / sizeof(MilKeyframePath);
    if (!c || cbData % sizeof(MilKeyframePath) || m_pAnimation || (pCmd->fAppend != 0) == (m_paths.GetCount() == 0) ||
        c > pCmd->cPaths || m_paths.GetCount() > pCmd->cPaths - c)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44875);
    for (UINT i = 0; i < c; ++i)
    {
        MilKeyframePath path;
        memcpy(&path, static_cast<const BYTE *>(pvData) + i * sizeof(path), sizeof(path));
        CMilSharedSectionDuce *pSection =
            static_cast<CMilSharedSectionDuce *>(pTable->GetResource(path.hSection, TYPE_SHAREDSECTION));
        const BYTE *pb = pSection ? pSection->Resolve(path.ibPath, path.cbPath) : nullptr;
        if (!pb)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44876);
        HRESULT hr = AddPath(pb, path.cbPath);
        if (FAILED(hr))
            return hr;
    }
    return S_OK;
}

// The path geometry a path animation is for (its property 4).
CMilNode *CMilKeyframeAnimationDuce::GetPathTarget() const
{
    CMilSlaveResource *pTarget;
    MIL_RESOURCE_TYPE type;
    if (!m_fHasTarget || FAILED(ResolveResource(m_hTarget, &pTarget, &type)) || type != TYPE_COMPOSITIONPATHGEOMETRY)
        return nullptr;
    return pTarget->GetMilNode();
}

// 19041's CInterpolatePathsOperation::Interpolate (0x18025E530): the first path, its points moved towards the second's
// in order; where the second has no more, they stay. Of an arc only the end point moves.
HRESULT CMilKeyframeAnimationDuce::SetOutputValue(const CMilExpressionValue &value)
{
    if (m_outputKind != MilExpressionKind::Path)
        return CMilBaseExpressionDuce::SetOutputValue(value);

    static const UINT c_rgcbSegments[] = {16, 8, 16, 28, 24, 32};   // Path::Segment::GetSize (0x18021F908)
    static const UINT c_rgcPoints[] = {1, 0, 1, 1, 2, 3};           // GetControlPoints (0x18021F7D8)
    HRESULT hr = S_OK;
    BYTE *pb = nullptr;
    UINT iA, iB, cb, ibB = 0, cPointsB = 0;
    MILCMD_RESOURCE_SETARRAY cmd = {MilCmdResourceSetArray, 0, MilNodeSlots::Geometry::PathData, 0, 0};
    CMilNode *pTarget = GetPathTarget();
    m_output = value;
    if (!pTarget || !(value.rgf[0] >= 0.0f) || !(value.rgf[1] >= 0.0f))
        return S_OK;
    iA = static_cast<UINT>(value.rgf[0]);
    iB = static_cast<UINT>(value.rgf[1]);
    if (iA >= m_paths.GetCount() || iB >= m_paths.GetCount())
        return S_OK;
    {
        const Path &a = m_paths[iA], &b = m_paths[iB];
        const float p = ClampUnit(value.rgf[2]);
        cb = a.cb;
        IFC(WPF::HrMalloc(0, 1, cb, &pb), 44877);
        memcpy(pb, a.pb, cb);
        for (UINT ib = 0; iA != iB && ib < cb;)
        {
            const UINT type = pb[ib];
            if (type >= ARRAYSIZE(c_rgcbSegments) || cb - ib < c_rgcbSegments[type])
                break;                      // VectorShape::AddPath refuses it
            for (UINT i = 0; i < c_rgcPoints[type]; ++i)
            {
                // The second path's next point.
                while (ibB < b.cb && b.pb[ibB] < ARRAYSIZE(c_rgcbSegments) && cPointsB >= c_rgcPoints[b.pb[ibB]])
                {
                    ibB += c_rgcbSegments[b.pb[ibB]];
                    cPointsB = 0;
                }
                if (ibB >= b.cb || b.pb[ibB] >= ARRAYSIZE(c_rgcbSegments) || b.cb - ibB < c_rgcbSegments[b.pb[ibB]])
                    break;
                float rgA[2], rgB[2];
                memcpy(rgA, pb + ib + 8 + i * sizeof(rgA), sizeof(rgA));
                memcpy(rgB, b.pb + ibB + 8 + cPointsB++ * sizeof(rgB), sizeof(rgB));
                rgA[0] = (1.0f - p) * rgA[0] + p * rgB[0];
                rgA[1] = (1.0f - p) * rgA[1] + p * rgB[1];
                memcpy(pb + ib + 8 + i * sizeof(rgA), rgA, sizeof(rgA));
            }
            ib += c_rgcbSegments[type];
        }
    }
    cmd.cbArray = cb;
    IFC(pTarget->ProcessSetArray(nullptr, &cmd, pb, cb), 44878);
Cleanup:
    if (pb)
        WPF::g_pProcessHeap->Free(pb);
    return hr;
}

bool CMilKeyframeAnimationDuce::IsDriverAtEnd() const
{
    CMilSlaveHandleTable *pTable = m_hDriver && m_pChannel ? m_pChannel->GetChannelTable() : nullptr;
    CMilSlaveResource *pDriver = pTable ? pTable->GetResource(m_hDriver, TYPE_ANIMATION) : nullptr;
    return pDriver && (static_cast<CMilAnimationDuce *>(pDriver)->m_flags & CMilAnimationDuce::AtEnd);
}

// 19041 CKeyframeAnimation::SetProperty (0x1800C3AB0). Its property 24: XAML's storyboards run a keyframe animation this
// way. The driver has the begin times, waits and repeats; this one stops when the driver is at its end. Properties 31
// (SetPlaybackRate 0x1800D7CD8) and 33 (SetProgress 0x1800D5AA4) are what an application animates of its controller.
// (19041's other properties, the delay and a time scale, are not here.)
HRESULT CMilKeyframeAnimationDuce::SetProperty(UINT property, float value)
{
    switch (property)
    {
    case MilAnimatedProperty::KeyframeProgress:
        m_driverProgress = ClampUnit(value);
        if (m_playback != Playback::Stop && IsDriverAtEnd())
            m_pendingPlayback = Playback::Stop;
        return S_OK;
    case MilAnimatedProperty::KeyframePlaybackRate:
        // Between a 16th and 16 times, either way, or 0.
        if (value > 0.0f)
            m_playbackRate = value < 0.0625f ? 0.0625f : value > 16.0f ? 16.0f : value;
        else if (value < 0.0f)
            m_playbackRate = value > -0.0625f ? -0.0625f : value < -16.0f ? -16.0f : value;
        else
            m_playbackRate = 0.0f;
        if (m_pAnimation)
            m_pAnimation->SetBackward(m_playbackRate < 0.0f);
        return S_OK;
    case MilAnimatedProperty::KeyframeSeekProgress:
        value = ClampUnit(value);
        if (value != m_progress)
        {
            m_progress = value;
            m_fSeekProgress = true;
        }
        return S_OK;
    default:
        return TraceHR(E_INVALIDARG, 44559);
    }
}

// 19041 CKeyframeAnimation::GetProperty (0x1801D10C0).
HRESULT CMilKeyframeAnimationDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    if (property == MilAnimatedProperty::KeyframePlaybackRate)
        pValue->SetScalar(m_playbackRate);
    else if (property == MilAnimatedProperty::KeyframeSeekProgress)
        pValue->SetScalar(m_progress);
    else
        return TraceHR(E_INVALIDARG, 44879);
    return S_OK;
}

void CMilKeyframeAnimationDuce::GetStartingValue(float *pValue) const
{
    memcpy(pValue, m_rgStartingValue, 4 * sizeof(float));
}

// 10240's CKeyframeAnimation::ProcessAddExpressionResources (0x180110EF0): appended, each a base expression of the
// channel; those before a bad handle stay.
HRESULT CMilKeyframeAnimationDuce::ProcessAddExpressionResources(
    CMilSlaveHandleTable *pTable, const MILCMD_KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES *pCmd, const void *pvData,
    UINT cbData)
{
    return AddExpressions(pTable, pCmd->cExpressions, pvData, cbData, &m_expressions);
}

// 10240's CKeyframeAnimation::ProcessUpdatePlaybackState (0x1801117DC): applied at the next computation. A play or
// pause of a stopped animation begins it at the time given, or the frame's. BUG FIX: 10240 counts a play of a stopped
// animation each time, so two before a frame keep frames coming for ever; ours counts it once.
HRESULT CMilKeyframeAnimationDuce::ProcessUpdatePlaybackState(const MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE *pCmd)
{
    if (!m_pAnimation || pCmd->state > Playback::Pause)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44533);
    m_pendingPlayback = pCmd->state;
    if (m_playback == Playback::Stop && pCmd->state != Playback::Stop)
    {
        m_qpcBegin = pCmd->fNow ? m_pComposition->GetFrameTime() : pCmd->qpcBegin;
        m_qpcLast = m_qpcBegin;
        m_lastFrame = ~0ull;
        if (pCmd->state == Playback::Play)
            SetCounted(true);
    }
    return S_OK;
}

// The value of the stop behavior, on the target.
HRESULT CMilKeyframeAnimationDuce::ApplyStop(CMilExpressionValueStack *pStack)
{
    UINT depth = pStack->GetDepth();
    m_pStack = pStack;
    HRESULT hr = m_pAnimation->Reset(true);
    m_pStack = nullptr;
    if (FAILED(hr))
        return TraceHR(hr, 44534);
    // 10240 reads the top whatever the depth; the engine of a playing animation always gives a value.
    if (pStack->GetDepth() > depth)
    {
        CMilExpressionValue value = pStack->Top();
        hr = SetOutputValue(value);
        if (FAILED(hr))
            return TraceHR(hr, 44535);
        pStack->Pop();
    }
    return S_OK;
}

// 19041 CKeyframeAnimation::ProcessSetBindingBroken (0x1800AD200): the application that stops a playing one gets the stop
// behavior's value too.
HRESULT CMilKeyframeAnimationDuce::ProcessSetBindingBroken(const MILCMD_BASEEXPRESSION_SETBINDINGBROKEN *pCmd)
{
    if (m_fHasTarget && pCmd->fStop && m_playback == Playback::Play)
    {
        CMilExpressionValueStack stack;
        ApplyStop(&stack);
        m_playback = Playback::Stop;
        m_pendingPlayback = Playback::Stop;
    }
    SetCounted(false);
    return CMilBaseExpressionDuce::ProcessSetBindingBroken(pCmd);
}

// 10240's CKeyframeAnimation::ApplyPlaybackStateChanges (0x180110924): a stop applies the stop behavior's value to the
// target (through the stack); a play from stopped lets the engine count the time since the begin.
HRESULT CMilKeyframeAnimationDuce::ApplyPlaybackStateChanges(CMilExpressionValueStack *pStack)
{
    if (m_pendingPlayback == m_playback)
        return S_OK;
    HRESULT hr;
    if (m_playback != Playback::Stop)
    {
        if (m_pendingPlayback == Playback::Stop)
        {
            hr = ApplyStop(pStack);
            if (FAILED(hr))
                return hr;
            // 19041 (0x1800AB9B8): one its driver ran to the end is complete.
            if (IsDriverAtEnd())
            {
                hr = QueueStateChange(MilExpressionEvent::Completed);
                if (FAILED(hr))
                    return TraceHR(hr, 44560);
            }
        }
        else if (m_pendingPlayback == Playback::Pause)
        {
            m_pAnimation->Pause();
        }
        else
        {
            hr = m_pAnimation->Play();
            if (FAILED(hr))
                return TraceHR(hr, 44536);
        }
    }
    else
    {
        hr = m_pAnimation->Play();
        if (FAILED(hr))
            return TraceHR(hr, 44537);
        if (ToMilliseconds(static_cast<INT64>(m_pComposition->GetFrameTime() - m_qpcBegin)) > 0)
            m_pAnimation->UpdateTime(0);
        if (m_pendingPlayback == Playback::Pause)
            m_pAnimation->Pause();
    }
    if (m_playback == Playback::Play)
    {
        if (m_pendingPlayback != Playback::Play)
            SetCounted(false);
    }
    else if (m_pendingPlayback == Playback::Play)
    {
        SetCounted(true);
    }
    m_playback = m_pendingPlayback;
    return S_OK;
}

// 10240's CKeyframeAnimation::ProcessExpressionKeyFrames (0x180111090): its expressions computed for the frame.
HRESULT CMilKeyframeAnimationDuce::ProcessExpressionKeyFrames()
{
    for (UINT i = 0; i < m_expressions.GetCount(); ++i)
    {
        bool fCycle = false;
        HRESULT hr = m_expressions[i]->CalculateValue(m_pStack, m_computingFrame, &fCycle);
        if (FAILED(hr))
            return TraceHR(hr, 44538);
    }
    return S_OK;
}

// 19041's CKeyframeAnimation::SampleStartingValue (0x1800AD0A8): the target's value, for the keyframes that take it.
HRESULT CMilKeyframeAnimationDuce::SampleStartingValue()
{
    memset(m_rgStartingValue, 0, sizeof(m_rgStartingValue));
    if (m_outputKind == MilExpressionKind::Path)
    {
        CMilNode *pTarget = GetPathTarget();
        if (m_iStartingPath != ~0u)
        {
            WPF::g_pProcessHeap->Free(m_paths[m_iStartingPath].pb);
            m_paths.RemoveAt(m_iStartingPath);
        }
        m_iStartingPath = ~0u;
        m_rgStartingValue[0] = -1.0f;       // none
        if (!pTarget || !pTarget->ArrayCount(MilNodeSlots::Geometry::PathData))
            return S_OK;
        const UINT i = m_paths.GetCount();
        HRESULT hr = AddPath(pTarget->ArrayBytes(MilNodeSlots::Geometry::PathData),
                             pTarget->ArrayCount(MilNodeSlots::Geometry::PathData));
        if (FAILED(hr))
            return hr;
        m_iStartingPath = i;
        m_rgStartingValue[0] = static_cast<float>(i);
        return S_OK;
    }
    CMilExpressionValue value;
    if (TryGetTargetValue(&value) && SUCCEEDED(ApplyTargetMask(&value)))
    {
        UINT c = value.GetChannelCount();
        memcpy(m_rgStartingValue, value.rgf, (c > 4 ? 4 : c) * sizeof(float));
    }
    return S_OK;
}

// 10240's CKeyframeAnimation::CalculateValueWorker (0x180110B20), 19041's (0x1800AB230): without keyframes, none of its
// own. The playback changes first, then a seek; then, from its last time to the frame's (none while that is ahead: no
// value, which fails the computation), the engine's value. A paused one that was sought plays for that value only. In
// the delay the target keeps its own value, or has the first one (the delay behavior). A completed one stops there and
// gives the stop behavior's value. One that has not started keeps its last value.
HRESULT CMilKeyframeAnimationDuce::CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle)
{
    UNREFERENCED_PARAMETER(pfCycle);
    if (!m_pAnimation)
        return S_FALSE;
    // The passes since its last one that computed nothing: this one was paused, and the time went on.
    const UINT64 qpcSkipped = m_pComposition->GetExpressionManager()->GetSkippedTime(m_lastFrame);
    if (m_qpcLast < qpcSkipped)
        m_qpcLast = qpcSkipped;
    HRESULT hr = ApplyPlaybackStateChanges(pStack);
    if (FAILED(hr))
        return TraceHR(hr, 44539);
    const UINT64 qpcFrame = m_pComposition->GetFrameTime();
    bool fSought = m_fSeekTime || m_fSeekProgress;
    m_fShowNow = false;
    if (fSought && m_playback != Playback::Stop)
    {
        if (m_fSeekTime)
        {
            double seconds = static_cast<double>(m_seekPosition) / 10000000.0;
            if (m_playback == Playback::Play && qpcFrame > m_qpcSeek)
                seconds += static_cast<double>(qpcFrame - m_qpcSeek) / m_pComposition->m_qpcFrequency.QuadPart;
            m_pAnimation->SeekTime(static_cast<float>(seconds));
        }
        else
        {
            m_fShowNow = m_pAnimation->SeekProgress(m_progress, m_fProgressWithDelay);
        }
        m_qpcLast = qpcFrame;
    }
    m_fSeekTime = false;
    m_fSeekProgress = false;
    INT64 ticks = static_cast<INT64>(qpcFrame - m_qpcLast);
    if (ticks < 0)
        return S_OK;

    if (!m_pAnimation->IsStarted())
    {
        if (!m_output.fValid)
            return S_FALSE;
        return TraceHR(pStack->Push(m_output), 44542);
    }

    m_pStack = pStack;
    const bool fPlayOnce = m_playback == Playback::Pause && (fSought || !m_output.fValid);
    if (fPlayOnce)
    {
        m_fQuiet = true;
        hr = m_pAnimation->Play();
    }
    if (m_pAnimation->IsDriven())
    {
        m_pAnimation->SetDrivenProgress(m_driverProgress);
    }
    else if (m_playback == Playback::Play)
    {
        int ms = ToMilliseconds(ticks);
        if (m_playbackRate != 1.0f)
            ms = CMilKeyframeSequence::Round(static_cast<float>(ms) * m_playbackRate);
        m_pAnimation->UpdateTime(ms);
    }
    m_qpcLast = qpcFrame;
    m_lastFrame = frame;

    const bool fOwnValue = m_pAnimation->IsWaiting() && !m_fShowNow &&
                           m_delayBehavior == MilKeyframeDelayBehavior::TargetsOwnValue;
    if (SUCCEEDED(hr) && !fOwnValue)
    {
        if (m_fExpressionKeyframesPending)
        {
            m_fExpressionKeyframesPending = false;
            hr = SampleStartingValue();
            if (SUCCEEDED(hr))
                hr = ProcessExpressionKeyFrames();
            if (FAILED(hr))
                m_fExpressionKeyframesPending = true;
        }
        if (SUCCEEDED(hr))
        {
            m_pAnimation->Calculate();
            hr = m_pAnimation->Commit();
        }
        if (SUCCEEDED(hr) && m_pAnimation->IsCompleted())
        {
            pStack->Pop();
            hr = m_pAnimation->Reset(true);
            if (SUCCEEDED(hr) && fPlayOnce)
            {
                hr = m_pAnimation->Play();
            }
            else if (SUCCEEDED(hr))
            {
                m_playback = Playback::Stop;
                m_pendingPlayback = Playback::Stop;
                SetCounted(false);
            }
        }
    }
    if (fPlayOnce)
    {
        m_pAnimation->Pause();
        m_fQuiet = false;
    }
    m_pStack = nullptr;
    if (FAILED(hr) || !fOwnValue)
        return TraceHR(hr, 44541);
    if (m_outputKind == MilExpressionKind::Path)        // which is no value of its target's
    {
        const float rgNone[3] = {-1.0f, -1.0f, 0.0f};
        return TraceHR(pStack->PushValue(E::Vector3, rgNone), 44880);
    }
    return S_FALSE;
}

// 10240's CKeyframeAnimation::OnAnimationEvent (0x180110DB0): completed, queued for the application; stopped, queued
// only when it ran (started) with a target; started, not told, but its keyframe expressions are computed again.
HRESULT CMilKeyframeAnimationDuce::OnAnimationEvent(UINT event)
{
    if (m_fQuiet)
        return S_OK;
    m_fExpressionKeyframesPending = false;
    switch (event)
    {
    case MilExpressionEvent::Completed:
        return TraceHR(QueueStateChange(MilExpressionEvent::Completed), 44543);
    case MilExpressionEvent::Stopped:
        if (m_state == MilExpressionEvent::Started && m_fHasTarget)
            return TraceHR(QueueStateChange(MilExpressionEvent::Stopped), 44544);
        return S_OK;
    case MilExpressionEvent::Started:
        m_state = MilExpressionEvent::Started;
        m_fExpressionKeyframesPending = true;
        return S_OK;
    default:
        return TraceHR(E_INVALIDARG, 44545);
    }
}

// 10240's CKeyframeAnimation::ProcessInnerExpression (0x180111120): computed for the frame, a scalar or vector's floats.
HRESULT CMilKeyframeAnimationDuce::ProcessInnerExpression(UINT i, float *pValue)
{
    HRESULT hr = S_OK;
    if (i >= m_expressions.GetCount() || !m_pStack)
    {
        hr = TraceHR(E_FAIL, 44546);
    }
    else
    {
        CMilBaseExpressionDuce *pExpression = m_expressions[i];
        bool fCycle = false;
        hr = pExpression->CalculateValue(m_pStack, m_computingFrame, &fCycle);
        if (FAILED(hr))
        {
            TraceHR(hr, 44547);
        }
        else
        {
            const CMilExpressionValue &value = pExpression->m_output;
            if (value.type != E::Scalar && value.type != E::Vector2 && value.type != E::Vector3 &&
                value.type != E::Vector4)
                hr = TraceHR(E_FAIL, 44548);
            else
                memcpy(pValue, value.rgf, value.GetChannelCount() * sizeof(float));
        }
    }
    if (FAILED(hr))
        memset(pValue, 0, 4 * sizeof(float));
    return hr;
}

// 10240's CKeyframeAnimation::SetScalarValue (0x1801118A0) .. SetVector4Value (0x180111920): pushed; a failure shows
// as the stack's depth (CalculateValue's check).
HRESULT CMilKeyframeAnimationDuce::PushValue(UINT type, const float *pValue)
{
    if (m_pStack)
        TraceHR(m_pStack->PushValue(type, pValue), 44549);
    return S_OK;
}
