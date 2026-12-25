// docs/CMilAnimationDuce.md (OpenDWM; 10240's CAnimation, CAnimationInterpolator, CSharedSectionAnimationPrimitiveBuffer)

#include "CMilAnimationDuce.h"

#include <float.h>
#include <math.h>

#include "CComposition.h"
#include "CMilAnimationTriggerDuce.h"
#include "CMilSharedSectionDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CStatistics.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"

namespace
{
const UINT c_iNone = 0xFFFFFFFF;

bool IsTimeControl(UINT type)
{
    return type == MilAnimationPrimitiveType::Repeat || type == MilAnimationPrimitiveType::Reverse ||
           type == MilAnimationPrimitiveType::Hold;
}

// 10240's CAnimationInterpolator::TransformTime (0x180007EA0): where a repeat, a reverse or a hold sends time t.
INT64 TransformTime(const MilAnimationPrimitive &primitive, const MilAnimationPrimitive &first, INT64 t)
{
    switch (primitive.type)
    {
    case MilAnimationPrimitiveType::Repeat:
    {
        // The duration before the repeat, again and again; never before the first segment.
        UINT64 phase = 0;
        if (primitive.duration)
            phase = static_cast<UINT64>(t - primitive.time) % primitive.duration;
        INT64 r = static_cast<INT64>(phase + static_cast<UINT64>(primitive.time) - primitive.duration);
        return r < first.time ? primitive.time : r;
    }
    case MilAnimationPrimitiveType::Reverse:
    {
        INT64 d = t - primitive.time;
        INT64 span = primitive.time - first.time;
        if (d > span)
            d = span;
        return primitive.time - d;
    }
    case MilAnimationPrimitiveType::Hold:
        return primitive.time;
    }
    return 0;
}
}

// 10240's CAnimation::CAnimation (0x1800222AC): its begin and reference times are the frame's.
CMilAnimationDuce::CMilAnimationDuce(CComposition *pComposition) : CMilBaseAnimationDuce(pComposition)
{
    m_qpcBegin = pComposition->GetFrameTime();
    m_qpcReference = m_qpcBegin;
    m_iCurrent = c_iNone;
}

// 10240's CAnimation::~CAnimation (0x180023464): a running animation leaves its bound properties at its value of this
// frame, then ends, and leaves its trigger's list. 10240 unregisters it only when it had not ended; ours always does, so
// that an animation given new primitives after its end (which registers it again) leaves no pointer behind in the
// composition.
CMilAnimationDuce::~CMilAnimationDuce()
{
    if (!(m_flags & Ended) && m_fHasPrimitives && m_bindings.GetCount())
        UpdateAnimateValues();
    if (m_pSection)
        m_pSection->Release();
    m_pSection = nullptr;
    if (m_pHandoffSource)
        m_pHandoffSource->Release();
    m_pHandoffSource = nullptr;
    if (m_pChannel)
        m_pChannel->Release();
    m_pChannel = nullptr;
    EndAnimation();
    if (m_pTrigger)
    {
        m_pTrigger->RemoveAnimation(this);
        m_pTrigger->Release();
        m_pTrigger = nullptr;
    }
}

// 10240's CAnimation::IsOfType (0x180022530): 75, and 74, the base animation.
bool CMilAnimationDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_ANIMATION || type == TYPE_BASEANIMATION;
}

// ---------------------------------------------------------------------------------------------------------------------
// Commands (the bindings are the base animation's).

// 10240's dispatcher, ANIMATION_BEGINTIME (inline in CComposition::ProcessCommandBatch 0x18004D980).
HRESULT CMilAnimationDuce::ProcessSetBeginTime(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETBEGINTIME *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_qpcBegin = pCmd->qpcBegin;
    m_qpcReference = pCmd->qpcBegin;
    return S_OK;
}

// 10240's CAnimation::ProcessSetPrimitives (0x180022344) and CSharedSectionAnimationPrimitiveBuffer::Create
// (0x180081588): the section, read every frame. The animation runs from now on, unless it waits for a trigger that has
// not fired.
HRESULT CMilAnimationDuce::ProcessSetPrimitives(CMilSlaveHandleTable *pTable,
                                                const MILCMD_ANIMATION_SETPRIMITIVES *pCmd)
{
    CMilSharedSectionDuce *pSection = nullptr;
    if (pCmd->hSection)
        pSection = static_cast<CMilSharedSectionDuce *>(pTable->GetResource(pCmd->hSection, TYPE_SHAREDSECTION));
    if (pSection)
        pSection->AddRef();
    if (m_pSection)
        m_pSection->Release();
    m_pSection = pSection;
    m_cbPrimitives = pCmd->cbPrimitives;
    m_ibPrimitives = pCmd->ibPrimitives;
    m_fHasPrimitives = true;
    if (!m_pTrigger || m_pTrigger->m_qpcFired)
        RegisterAnimateResource();
    return S_OK;
}

// 10240's CAnimation::ProcessSetTrigger (0x180007350): the animation joins the trigger's list; a trigger that has fired
// gives it its begin time at once. The kernel sends it once per animation, before the primitives (win32kbase
// CAnimationMarshaler::SetReferenceProperty 0x1C0025830, EmitUpdateCommands 0x1C0025400). BUG FIX: 10240 dereferences an
// unknown trigger (crash); ours fails the command. A second trigger replaces the first (10240 keeps the animation in
// both lists and leaks a reference).
HRESULT CMilAnimationDuce::ProcessSetTrigger(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETTRIGGER *pCmd)
{
    CMilAnimationTriggerDuce *pTrigger =
        static_cast<CMilAnimationTriggerDuce *>(pTable->GetResource(pCmd->hTrigger, TYPE_ANIMATIONTRIGGER));
    if (!pTrigger)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44041);
    if (pTrigger == m_pTrigger)
        return S_OK;
    HRESULT hr = pTrigger->AddAnimation(this);
    if (FAILED(hr))
        return TraceHR(hr, 44042);
    pTrigger->AddRef();
    if (m_pTrigger)
    {
        m_pTrigger->RemoveAnimation(this);
        m_pTrigger->Release();
    }
    m_pTrigger = pTrigger;
    if (pTrigger->m_qpcFired)
    {
        m_qpcBegin = pTrigger->m_qpcFired;
        m_qpcReference = pTrigger->m_qpcFired;
    }
    return S_OK;
}

// 10240's CAnimationTrigger::ProcessTrigger (0x180008840), for each of its animations: one with primitives begins
// (begin and reference time) and runs.
void CMilAnimationDuce::OnTrigger(UINT64 qpcTime)
{
    if (!m_fHasPrimitives)
        return;
    m_qpcBegin = qpcTime;
    m_qpcReference = qpcTime;
    RegisterAnimateResource();
}

// 10240's CAnimation::ProcessSetHandoff (0x180007520).
HRESULT CMilAnimationDuce::ProcessSetHandoff(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETHANDOFF *pCmd)
{
    m_handoffType = pCmd->handoffType;
    m_handoffDuration = pCmd->duration;
    if (pCmd->hSource)
    {
        CMilAnimationDuce *pSource =
            static_cast<CMilAnimationDuce *>(pTable->GetResource(pCmd->hSource, TYPE_ANIMATION));
        if (pSource)
            pSource->AddRef();
        if (m_pHandoffSource)
            m_pHandoffSource->Release();
        m_pHandoffSource = pSource;
        m_flags = pCmd->fSourcePaused ? m_flags | SourcePaused : m_flags & ~SourcePaused;
        m_sourceOffset = pCmd->sourceOffset;
        m_qpcSourceReference = pCmd->qpcSourceReference;
    }
    m_handoffValue = pCmd->value;
    return S_OK;
}

// 10240's CAnimation::ProcessSetPaused (0x180007584): the time stops at the frame's, or goes on from it.
HRESULT CMilAnimationDuce::ProcessSetPaused(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETPAUSED *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT64 now = m_pComposition->GetFrameTime();
    if (now >= m_qpcBegin)
    {
        if (!(m_flags & Paused) && pCmd->fPaused)
            m_offset += static_cast<INT64>(now - m_qpcReference);
        else if ((m_flags & Paused) && !pCmd->fPaused)
            m_qpcReference = now;
    }
    m_flags = pCmd->fPaused ? m_flags | Paused : m_flags & ~Paused;
    return S_OK;
}

// 10240's CAnimation::ProcessSetSeek (0x1800223EC).
HRESULT CMilAnimationDuce::ProcessSetSeek(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETSEEK *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT64 now = m_pComposition->GetFrameTime();
    if (pCmd->qpcReference)
        m_qpcReference = pCmd->qpcReference;
    else if (now >= m_qpcBegin)
        m_qpcReference = now;
    m_offset = pCmd->offset;
    return S_OK;
}

// 10240's dispatcher, ANIMATION_SETINSTANCE (inline in CComposition::ProcessCommandBatch 0x18004D980).
HRESULT CMilAnimationDuce::ProcessSetInstance(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_SETINSTANCE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    m_flags |= Instance;
    return S_OK;
}

// 10240's CAnimation::ProcessSetCallbackId (0x180022494): the id, and the conversation of the channel the command came
// on (CHANNEL_SETCALLBACKID's). 10240 copies the conversation the channel has then; ours posts to the channel, which
// sends to the one it has when the message comes.
HRESULT CMilAnimationDuce::ProcessSetCallbackId(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                const MILCMD_ANIMATION_SETCALLBACKID *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_callbackId = pCmd->callbackId;
    pChannel->AddRef();
    if (m_pChannel)
        m_pChannel->Release();
    m_pChannel = pChannel;
    return S_OK;
}

// 10240's CAnimation::ProcessAddTimeEvents (0x18002242C): appended.
HRESULT CMilAnimationDuce::ProcessAddTimeEvents(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_ADDTIMEEVENTS *pCmd,
                                                const void *pvData, UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    HRESULT hr = m_timeEvents.AddMultipleAndSet(static_cast<const MilAnimationTimeEvent *>(pvData),
                                                cbData / sizeof(MilAnimationTimeEvent));
    if (FAILED(hr))
        return TraceHR(hr, 40903);
    return S_OK;
}

// 10240's dispatcher, 0x81 (inline in CComposition::ProcessCommandBatch 0x18004D980).
HRESULT CMilAnimationDuce::ProcessClearTimeEvents(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_ANIMATION_CLEARTIMEEVENTS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    m_timeEvents.Reset();
    m_iNextTimeEvent = 0;
    return S_OK;
}

// ---------------------------------------------------------------------------------------------------------------------
// The frame.

// 10240's CAnimation::UpdateAnimateValues (0x1800228A0): nothing before the begin time or without a binding. The value
// goes into every bound property, the application hears of the time events passed, and an animation at its end ends,
// unless it is an instance.
void CMilAnimationDuce::UpdateAnimateValues()
{
    UINT64 now = m_pComposition->GetFrameTime();
    if (now < m_qpcBegin || !m_bindings.GetCount())
        return;
    m_flags |= Evaluated;
    INT64 t = m_offset;
    if (!(m_flags & Paused))
        t += static_cast<INT64>(now - m_qpcReference);

    float value = 0.0f;
    bool fEnd = false;
    bool fValue = GetAnimationValue(t, &value, &fEnd);
    m_flags = fEnd ? m_flags | AtEnd : m_flags & ~AtEnd;
    if (fValue)
        SetBoundProperties(MilExpressionType::Scalar, &value);
    SendTimeEvents(t);
    if ((m_flags & (AtEnd | Instance)) == AtEnd)
        EndAnimation();
}

// 10240's CAnimation::UpdateAnimateValues (0x1800228A0), its last loop: each time event the animation's time t reached
// (a signed comparison), once and in order, with a value or without.
void CMilAnimationDuce::SendTimeEvents(INT64 t)
{
    if (!m_pChannel || !m_callbackId)
        return;
    while (m_iNextTimeEvent < m_timeEvents.GetCount() && m_timeEvents[m_iNextTimeEvent].time <= t)
    {
        const MilAnimationTimeEvent &event = m_timeEvents[m_iNextTimeEvent];
        MIL_MESSAGE message = {};
        message.type = MilMessageClass::AnimationTimeEvent;
        message.animationTimeEvent.callbackId = m_callbackId;
        message.animationTimeEvent.rgValue[0] = event.rgValue[0];
        message.animationTimeEvent.rgValue[1] = event.rgValue[1];
        m_pChannel->PostMessageToChannel(&message);     // 10240 does not check what became of it
        ++m_iNextTimeEvent;
    }
}

// 10240's CAnimation::IsAnimate (0x180022820): not ended, bound, not at its end, and not paused once computed.
bool CMilAnimationDuce::IsAnimate() const
{
    if (HasEnded())
        return false;
    return m_bindings.GetCount() && !(m_flags & AtEnd) && (m_flags & (Evaluated | Paused)) != (Evaluated | Paused);
}

// 10240's CAnimation::HasEnded (0x180022510).
bool CMilAnimationDuce::HasEnded() const
{
    return (m_flags & Ended) || !m_fHasPrimitives;
}

// 10240's CAnimation::EndAnimation (0x180022788): the bound properties keep their last value.
void CMilAnimationDuce::EndAnimation()
{
    if (m_flags & Ended)
        return;
    ReleaseBindings();
    UnregisterAnimateResource();
    m_flags |= Ended;
}

// ---------------------------------------------------------------------------------------------------------------------
// The interpolator (10240's CAnimationInterpolator, at CAnimation +248).

// 10240's CSharedSectionAnimationPrimitiveBuffer::GetCount (0x180081660) and GetPrimitive (0x180081670).
const MilAnimationPrimitive *CMilAnimationDuce::GetPrimitives(UINT *pcPrimitives) const
{
    *pcPrimitives = m_cbPrimitives / sizeof(MilAnimationPrimitive);
    if (!m_pSection)
        return nullptr;
    return reinterpret_cast<const MilAnimationPrimitive *>(m_pSection->Resolve(m_ibPrimitives, m_cbPrimitives));
}

double CMilAnimationDuce::TimeInSeconds(INT64 ticks) const
{
    return static_cast<double>(ticks) / UInt64ToDoubleLegacy(m_pComposition->m_qpcFrequency.QuadPart);
}

// 10240's CAnimationInterpolator::GetInterpolatedValue (0x1800081F0), with FindCurrentPrimitive (0x180007FB0),
// InterpolateCubic (0x180007EF8) and InterpolateSinusoidal (0x18014A324); CAnimation::UpdateAnimateValues has the same
// inline. The segment at t (the last one that starts by then); a repeat, reverse or hold sends t back to an earlier
// segment. *pfEnd: the segment found at t is an end, or the last one and a hold.
bool CMilAnimationDuce::GetInterpolatedValue(INT64 t, float *pValue, bool *pfEnd)
{
    UINT c;
    const MilAnimationPrimitive *rg = GetPrimitives(&c);
    if (!rg || !c)
        return false;
    const MilAnimationPrimitive *pFirst = rg;
    const MilAnimationPrimitive *pLast = rg + c - 1;

    // The search starts at the last value's segment. (10240 reads that segment even when new primitives are fewer.)
    if (m_iCurrent != c_iNone && (m_iCurrent >= c || (rg + m_iCurrent)->time > t))
        m_iCurrent = c_iNone;
    for (UINT i = m_iCurrent; ++i < c && (rg + i)->time <= t;)
        m_iCurrent = i;
    if (m_iCurrent == c_iNone)
        return false;

    const MilAnimationPrimitive *p = rg + m_iCurrent;
    bool fEnd = p->type == MilAnimationPrimitiveType::End || (p->type == MilAnimationPrimitiveType::Hold && p == pLast);
    while (IsTimeControl(p->type))
    {
        if (p == pFirst)
            return false;
        t = TransformTime(*p, *pFirst, t);
        if (p->time < t)
            return false;
        for (;;)
        {
            --p;
            if (p->time <= t)
                break;
            if (p == pFirst)
                return false;
        }
    }

    float value;
    double dt = TimeInSeconds(t - p->time);
    switch (p->type)
    {
    case MilAnimationPrimitiveType::Cubic:
    {
        double dt2 = dt * dt;
        value = static_cast<float>(p->rgf[0] * dt2 * dt + p->rgf[1] * dt2 + p->rgf[2] * dt + p->rgf[3]);
        break;
    }
    case MilAnimationPrimitiveType::Sinusoidal:
        value = static_cast<float>(sin(p->rgf[2] * dt + p->rgf[3]) * p->rgf[1] + p->rgf[0]);
        break;
    case MilAnimationPrimitiveType::End:
        value = p->rgf[0];
        break;
    default:
        return false;
    }
    if (!_finite(value))
        return false;
    *pValue = value;
    if (pfEnd)
        *pfEnd = fEnd;
    return true;
}

// 10240's CAnimationInterpolator::GetAnimationValue (0x180097494): the value with the handoff applied.
bool CMilAnimationDuce::GetAnimationValue(INT64 t, float *pValue, bool *pfEnd)
{
    float value = 0.0f;
    if (!GetInterpolatedValue(t, &value, pfEnd))
        return false;
    UINT type = 0;
    float handoffValue = 0.0f;
    UINT64 duration = 0;
    if (!GetHandoffData(&type, &handoffValue, &duration))
        return false;
    if (type && !GetAdjustedHandoffValue(t, value, type, handoffValue, duration, &value))
        return false;
    *pValue = value;
    return true;
}

// 10240's CAnimation::GetHandoffData (0x180022610): a source animation that began no later than this one gives the
// handoff value once, its value when this one began, and is let go. The application hears of the value once, when it is
// known. A source cycle would recurse forever in 10240; here it gives no value.
bool CMilAnimationDuce::GetHandoffData(UINT *pType, float *pValue, UINT64 *pDuration)
{
    if (m_pHandoffSource && m_pHandoffSource->m_qpcBegin <= m_qpcBegin)
    {
        if (m_fInHandoff)
            return false;
        INT64 t = m_sourceOffset;
        if (!(m_flags & SourcePaused))
            t += static_cast<INT64>(m_qpcBegin - m_qpcSourceReference);
        m_fInHandoff = true;
        bool fValue = m_pHandoffSource->GetAnimationValue(t, &m_handoffValue, nullptr);
        m_fInHandoff = false;
        if (!fValue)
            return false;
        m_pHandoffSource->Release();
        m_pHandoffSource = nullptr;
    }
    *pType = m_handoffType;
    *pValue = m_handoffValue;
    *pDuration = m_handoffDuration;
    if (!(m_flags & HandoffSent) && m_pChannel && m_callbackId)
    {
        MIL_MESSAGE message = {};
        message.type = MilMessageClass::AnimationHandoffValue;
        message.animationHandoffValue.callbackId = m_callbackId;
        message.animationHandoffValue.value = m_handoffValue;
        m_pChannel->PostMessageToChannel(&message);
        m_flags |= HandoffSent;
    }
    return true;
}

// 10240's CAnimationInterpolator::EnsureHandoffCachedData (0x180008048), once: the curve's values at time 0 and at the
// handoff's duration, the distance of the handoff value from the start, and the ratio that maps the curve's span onto
// the span from the handoff value to the end (none when the curve barely moves).
bool CMilAnimationDuce::EnsureHandoffCachedData(float value, UINT64 duration)
{
    if (m_handoffFlags & 2)
        return true;
    float start = 0.0f;
    if (!GetInterpolatedValue(0, &start, nullptr) ||
        !GetInterpolatedValue(static_cast<INT64>(duration), &m_handoffEnd, nullptr))
    {
        return false;
    }
    bool fValid = true;
    float span = m_handoffEnd - start;
    if (1.1920929e-6f > static_cast<float>(fabs(static_cast<double>(span))))
    {
        m_handoffFlags &= ~1;
    }
    else
    {
        m_handoffFlags |= 1;
        m_handoffRatio = (m_handoffEnd - value) / span;
        fValid = _finite(m_handoffRatio) != 0;
    }
    if (fValid)
    {
        m_handoffFlags |= 2;
        m_handoffDelta = value - start;
    }
    return fValid;
}

// 10240's CAnimationInterpolator::GetAdjustedHandoffValue (0x18000813C). Blend: until the duration, the curve scaled
// about its end so that it starts at the handoff value (or, for a curve that barely moves, the distance fading out over
// the duration); Offset: the curve moved by the distance throughout.
bool CMilAnimationDuce::GetAdjustedHandoffValue(INT64 t, float value, UINT type, float handoffValue, UINT64 duration,
                                                float *pValue)
{
    bool fValid = EnsureHandoffCachedData(handoffValue, duration);
    if (fValid)
    {
        if (type == MilAnimationHandoff::Blend)
        {
            if (t <= static_cast<INT64>(duration))
            {
                if (m_handoffFlags & 1)
                {
                    value = (value - m_handoffEnd) * m_handoffRatio + m_handoffEnd;
                }
                else
                {
                    // In floats, the duration converted as an unsigned value straight from its 64 bits.
                    float fDuration = static_cast<float>(static_cast<INT64>(duration));
                    if (static_cast<INT64>(duration) < 0)
                        fDuration += 1.8446744e19f;
                    value = (1.0f - static_cast<float>(t) / fDuration) * m_handoffDelta + value;
                }
            }
        }
        else if (type == MilAnimationHandoff::Offset)
        {
            value += m_handoffDelta;
        }
    }
    if (!_finite(value))
        return false;
    *pValue = value;
    return fValid;
}
