// PORT10: a user's input for the interaction trackers (InteractionInput.h). The pointer flags and the layouts are the
// SDK's (winuser.h, interactioncontext.h), which declares them for Windows 8 and later only.

#include "platform/InteractionInput.h"

#include <math.h>
#include <string.h>

#include "CComposition.h"
#include "WPF.h"
#include "milcore.h"
#include "platform/DragRegions.h"
#include "platform/Platform.h"

namespace
{
const DWORD c_pointerTypePen = 3;
const UINT c_railsStateRailed = 2;
const DWORD c_pointerFlagDown = 0x00010000;
const DWORD c_pointerFlagsGone = 0x00840000;    // POINTER_FLAG_UP, and win32k's own of a contact that is lost

// interactioncontext.h
struct InteractionConfiguration
{
    UINT interactionId;     // 1 manipulation, 2 tap, 4 hold
    UINT enable;
};
enum ConfigurationFlags : UINT
{
    Manipulation = 0x1,
    TranslationX = 0x2,
    TranslationY = 0x4,
    Scaling = 0x10,
    RailsX = 0x100,
    RailsY = 0x200,
    MultipleFingerPanning = 0x800,
};
enum Property : UINT
{
    MeasurementUnits = 1,   // 0 HIMETRIC, 1 the screen's
    UiFeedback = 2,
    FilterPointers = 3,
};
struct InteractionOutput
{
    UINT interactionId;
    UINT interactionFlags;
    UINT inputType;
    float x, y;
    struct
    {
        float translationX, translationY, scale, expansion, rotation;
    } delta, cumulative;
    struct
    {
        float x, y, expansion, angular;
    } velocity;
    UINT railsState;
};
typedef void *HContext;
typedef void(CALLBACK *PFN_Output)(void *pvContext, const void *pvOutput);
typedef HRESULT(WINAPI *PFN_CreateInteractionContext)(HContext *ph);
typedef HRESULT(WINAPI *PFN_DestroyInteractionContext)(HContext h);
typedef HRESULT(WINAPI *PFN_ResetInteractionContext)(HContext h);
typedef HRESULT(WINAPI *PFN_SetPropertyInteractionContext)(HContext h, UINT property, UINT value);
typedef HRESULT(WINAPI *PFN_SetInteractionConfigurationInteractionContext)(HContext h, UINT c,
                                                                           const InteractionConfiguration *prg);
typedef HRESULT(WINAPI *PFN_RegisterOutputCallbackInteractionContext)(HContext h, PFN_Output pfn, void *pvContext);
typedef HRESULT(WINAPI *PFN_ProcessPointerFramesInteractionContext)(HContext h, UINT cEntries, UINT cPointers,
                                                                    const InteractionInput::PointerInfo *prg);
typedef HRESULT(WINAPI *PFN_SetMouseWheelParameterInteractionContext)(HContext h, UINT parameter, float value);
typedef BOOL(WINAPI *PFN_GetPointerDeviceRects)(HANDLE hDevice, RECT *prcDevice, RECT *prcDisplay);
typedef LONG(WINAPI *PFN_NtDCompositionUpdatePointerCapture)(UINT processId, UINT pointerId);

SRWLOCK s_listLock = SRWLOCK_INIT;
InteractionInput *s_pFirst = nullptr;

// The input thread's contacts, each with its interaction and what its window hears it through.
struct Contact
{
    UINT pointerId;
    InteractionInput *pInput;       // a reference
    HANDLE hSink;                   // the contact's own, or nullptr
    InteractionInput::PointerInfo down;     // its first frame
};
Contact s_rgContacts[InteractionInput::c_maxContacts];
UINT s_cContacts = 0;

UINT64 Microseconds(UINT64 qpc)
{
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    const UINT64 f = frequency.QuadPart;
    return qpc / f * 1000000 + qpc % f * 1000000 / f;
}

}

InteractionInput::InteractionInput(CComposition *pComposition)
{
    memset(this, 0, sizeof(*this));
    m_cRef = 1;
    m_pComposition = pComposition;
    m_rgfRails[0] = m_rgfRails[1] = true;       // until the application says otherwise
    m_motion.scale = m_motion.wheelScale = 1.0f;
}

InteractionInput::~InteractionInput()
{
    void *const rgh[] = {m_hContacts, m_hWheel};
    for (void *h : rgh)
    {
        if (h)
            PLATFORM_CALL(DestroyInteractionContext, PFN_DestroyInteractionContext)(h);
    }
}

void InteractionInput::Release()
{
    if (InterlockedDecrement(&m_cRef) == 0)
    {
        this->~InteractionInput();
        WPF::g_pProcessHeap->Free(this);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The composition thread's

void InteractionInput::Close()
{
    SetId(0);
    AcquireSRWLockExclusive(&m_lock);
    m_pComposition = nullptr;
    ReleaseSRWLockExclusive(&m_lock);
}

void InteractionInput::SetId(UINT id)
{
    AcquireSRWLockExclusive(&s_listLock);
    for (InteractionInput **pp = &s_pFirst; *pp; pp = &(*pp)->m_pNext)
    {
        if (*pp == this)
        {
            *pp = m_pNext;
            break;
        }
    }
    m_id = id;
    if (id)
    {
        m_pNext = s_pFirst;
        s_pFirst = this;
    }
    ReleaseSRWLockExclusive(&s_listLock);
}

void InteractionInput::SetConfiguration(UINT input, UINT flags)
{
    AcquireSRWLockExclusive(&m_lock);
    m_rgFlags[input] = flags;
    ReleaseSRWLockExclusive(&m_lock);
}

void InteractionInput::SetRails(bool fX, bool fY)
{
    AcquireSRWLockExclusive(&m_lock);
    m_rgfRails[0] = fX;
    m_rgfRails[1] = fY;
    ReleaseSRWLockExclusive(&m_lock);
}

// 19041's CInteraction capture (0xC5) and CInteractionContextWrapper::GetBufferedOutputRaw (0x180230260): what the
// contact did since the time is the interaction's, even when it went up meanwhile.
bool InteractionInput::Capture(UINT pointerId, UINT64 time, InteractionInput *pBy)
{
    UINT rgFlags[ARRAYSIZE(m_rgFlags)];
    AcquireSRWLockShared(&pBy->m_lock);
    memcpy(rgFlags, pBy->m_rgFlags, sizeof(rgFlags));
    ReleaseSRWLockShared(&pBy->m_lock);

    AcquireSRWLockExclusive(&m_lock);
    bool fKnown = false;
    for (UINT i = 0; i < m_cContacts; ++i)
        fKnown = fKnown || m_rgContacts[i] == pointerId;
    if (fKnown)
        m_capturedFlags |= rgFlags[m_motion.input];
    if (fKnown && !m_fCaptured)
    {
        m_fCaptured = true;
        for (UINT i = 0; i < m_cMovements; ++i)
        {
            const Movement &movement = m_rgMovements[i];
            if (movement.time < time)
                continue;
            m_motion.rgTranslation[0] += movement.rgTranslation[0];
            m_motion.rgTranslation[1] += movement.rgTranslation[1];
            m_motion.scale *= movement.scale;
        }
        m_cMovements = 0;
        m_motion.fEnded = !m_cDown;
    }
    ReleaseSRWLockExclusive(&m_lock);
    return fKnown;
}

bool InteractionInput::Take(Motion *pMotion)
{
    AcquireSRWLockExclusive(&m_lock);
    m_motion.fContact = m_fCaptured && m_cDown;
    m_motion.fManipulating = m_fCaptured && m_fManipulating;
    *pMotion = m_motion;
    m_motion.fEnded = m_motion.fWheel = false;
    m_motion.rgTranslation[0] = m_motion.rgTranslation[1] = 0.0f;
    m_motion.rgWheelTranslation[0] = m_motion.rgWheelTranslation[1] = 0.0f;
    m_motion.scale = m_motion.wheelScale = 1.0f;
    ReleaseSRWLockExclusive(&m_lock);
    return pMotion->fContact || pMotion->fEnded || pMotion->fWheel;
}

// ---------------------------------------------------------------------------------------------------------------------
// The input thread's

// The tracker takes the input in the next frame: there is one. With the lock.
void InteractionInput::Wake()
{
    if (m_pComposition)
        m_pComposition->ScheduleCompositionPass();
}

void InteractionInput::OnContactDown(UINT pointerId, UINT input)
{
    AcquireSRWLockExclusive(&m_lock);
    if (!m_cDown)
    {
        m_motion.input = input;
        m_cContacts = m_cMovements = m_capturedFlags = 0;
        m_fCaptured = m_fManipulating = m_motion.fRefused = false;
    }
    if (m_cContacts < c_maxContacts)
    {
        m_rgContacts[m_cContacts++] = pointerId;
        ++m_cDown;
    }
    ReleaseSRWLockExclusive(&m_lock);
}

void InteractionInput::OnContactUp(UINT pointerId)
{
    AcquireSRWLockExclusive(&m_lock);
    for (UINT i = 0; i < m_cContacts; ++i)
    {
        if (m_rgContacts[i] != pointerId || !m_cDown)
            continue;
        if (!--m_cDown && m_fCaptured)
        {
            m_motion.fEnded = true;
            Wake();
        }
        break;
    }
    ReleaseSRWLockExclusive(&m_lock);
}

void InteractionInput::OnMovement(UINT64 time, float x, float y, float scale, const float *pCenter,
                                  const float *pVelocity, float scaleVelocity, UINT rail)
{
    AcquireSRWLockExclusive(&m_lock);
    m_fManipulating = true;
    m_motion.fRefused = false;
    m_motion.rgCenter[0] = pCenter[0];
    m_motion.rgCenter[1] = pCenter[1];
    m_motion.rgVelocity[0] = pVelocity[0];
    m_motion.rgVelocity[1] = pVelocity[1];
    m_motion.scaleVelocity = scaleVelocity;
    m_motion.rail = rail;
    if (m_fCaptured)
    {
        m_motion.rgTranslation[0] += x;
        m_motion.rgTranslation[1] += y;
        m_motion.scale *= scale;
        Wake();
    }
    else
    {
        // A long wait for the application: the last one takes the rest.
        if (m_cMovements < c_maxMovements)
        {
            const Movement none = {time, {}, 1.0f};
            m_rgMovements[m_cMovements++] = none;
        }
        Movement &movement = m_rgMovements[m_cMovements - 1];
        movement.time = time;
        movement.rgTranslation[0] += x;
        movement.rgTranslation[1] += y;
        movement.scale *= scale;
    }
    ReleaseSRWLockExclusive(&m_lock);
}

// The recognizer sees a movement, but on no axis it looks for (measured: wucinput's nest.touch.x.only).
void InteractionInput::OnRefused()
{
    AcquireSRWLockExclusive(&m_lock);
    m_motion.fRefused = !m_fManipulating;
    ReleaseSRWLockExclusive(&m_lock);
}

void InteractionInput::OnWheel(float x, float y, float scale, const float *pCenter)
{
    AcquireSRWLockExclusive(&m_lock);
    m_motion.fWheel = true;
    m_motion.rgWheelTranslation[0] += x;
    m_motion.rgWheelTranslation[1] += y;
    m_motion.wheelScale *= scale;
    m_motion.rgWheelCenter[0] = pCenter[0];
    m_motion.rgWheelCenter[1] = pCenter[1];
    Wake();
    ReleaseSRWLockExclusive(&m_lock);
}

bool InteractionInput::IsTaken()
{
    AcquireSRWLockShared(&m_lock);
    const bool fTaken = m_fCaptured && m_fManipulating;
    ReleaseSRWLockShared(&m_lock);
    return fTaken;
}

InteractionInput *InteractionInput::Find(UINT id)
{
    AcquireSRWLockShared(&s_listLock);
    InteractionInput *p = id ? s_pFirst : nullptr;
    while (p && p->m_id != id)
        p = p->m_pNext;
    if (p)
        p->AddRef();
    ReleaseSRWLockShared(&s_listLock);
    return p;
}

// 19041's CInteractionContextWrapper::ConfigureInteractionContext (0x18022FD74), EnsureInteractionContext
// (0x1802301A0). The wheel's context works in pixels, a contact's in the device's finer units. A contact's looks for the
// movements of all that captured it.
void InteractionInput::Configure(bool fWheel)
{
    void *&h = fWheel ? m_hWheel : m_hContacts;
    PFN_CreateInteractionContext pfnCreate = PLATFORM_CALL(CreateInteractionContext, PFN_CreateInteractionContext);
    if (!h && (!pfnCreate || FAILED(pfnCreate(&h))))
    {
        h = nullptr;
        return;
    }
    AcquireSRWLockShared(&m_lock);
    const UINT flags = fWheel        ? m_rgFlags[MilInteractionInput::MouseWheel]
                       : m_fCaptured ? m_capturedFlags
                                     : m_rgFlags[m_motion.input];
    const InteractionConfiguration rg[] = {
        {1, static_cast<UINT>(Manipulation | MultipleFingerPanning |
                              (flags & MilInteractionInput::PositionX ? TranslationX : 0) |
                              (flags & MilInteractionInput::PositionY ? TranslationY : 0) |
                              (flags & MilInteractionInput::Scale ? Scaling : 0) | (m_rgfRails[0] ? RailsX : 0) |
                              (m_rgfRails[1] ? RailsY : 0))},
        {2, 0},
        {4, 0}};
    ReleaseSRWLockShared(&m_lock);
    if (!fWheel)
        m_contactFlags = flags;
    PFN_SetPropertyInteractionContext pfnSetProperty =
        PLATFORM_CALL(SetPropertyInteractionContext, PFN_SetPropertyInteractionContext);
    PLATFORM_CALL(ResetInteractionContext, PFN_ResetInteractionContext)(h);
    pfnSetProperty(h, MeasurementUnits, fWheel ? 1 : 0);
    pfnSetProperty(h, FilterPointers, FALSE);
    pfnSetProperty(h, UiFeedback, FALSE);
    PLATFORM_CALL(SetInteractionConfigurationInteractionContext, PFN_SetInteractionConfigurationInteractionContext)
    (h, ARRAYSIZE(rg), rg);
    PLATFORM_CALL(RegisterOutputCallbackInteractionContext, PFN_RegisterOutputCallbackInteractionContext)
    (h, OnOutput, this);
}

// One around it captured the contact too: its movements count, until something moves. A context takes no other
// configuration while a contact is down (E_ILLEGAL_METHOD_CALL): it starts again, from where the contacts came down.
void InteractionInput::Reconfigure(const PointerInfo &info)
{
    AcquireSRWLockExclusive(&m_lock);
    const bool fChanged = m_fCaptured && !m_fManipulating && m_capturedFlags != m_contactFlags;
    if (fChanged)
        m_motion.fRefused = false;
    ReleaseSRWLockExclusive(&m_lock);
    if (!fChanged)
        return;
    Configure(false);
    for (UINT i = 0; i < s_cContacts; ++i)
    {
        const Contact &contact = s_rgContacts[i];
        if (contact.pInput != this || (contact.pointerId == info.pointerId && (info.pointerFlags & c_pointerFlagDown)))
            continue;
        m_info = contact.down;
        PLATFORM_CALL(ProcessPointerFramesInteractionContext, PFN_ProcessPointerFramesInteractionContext)
        (m_hContacts, 1, 1, &m_info);
    }
}

// 19041's CInteractionContextWrapper::ProcessInput (0x180230B20). It calls OnOutput.
void InteractionInput::Feed(const PointerInfo &info, bool fWheel)
{
    void *h = fWheel ? m_hWheel : m_hContacts;
    if (!h)
        return;
    m_fFeedingWheel = fWheel;
    if (!fWheel)
        Reconfigure(info);
    m_info = info;
    PLATFORM_CALL(ProcessPointerFramesInteractionContext, PFN_ProcessPointerFramesInteractionContext)(h, 1, 1, &m_info);
}

// 19041's CInteractionContextWrapper::InteractionContextCallback (0x18023083C), TransformOutput (0x1802311E8). 19041
// predicts a contact's movement until the frame is on screen too (OutputPredictionInteractionContext); ours does not.
void CALLBACK InteractionInput::OnOutput(void *pvThis, const void *pvOutput)
{
    InteractionInput *p = static_cast<InteractionInput *>(pvThis);
    const InteractionOutput &output = *static_cast<const InteractionOutput *>(pvOutput);
    if (output.interactionId != Manipulation)
        return;
    const float scale = output.delta.scale != 0.0f ? output.delta.scale : 1.0f;
    if (p->m_fFeedingWheel)
    {
        // It begins and ends in the same call.
        if (output.delta.translationX == 0.0f && output.delta.translationY == 0.0f && scale == 1.0f)
            return;
        const float rgCenter[] = {static_cast<float>(p->m_info.ptPixelLocation.x),
                                  static_cast<float>(p->m_info.ptPixelLocation.y)};
        p->OnWheel(output.delta.translationX, output.delta.translationY, scale, rgCenter);
        return;
    }
    if (output.cumulative.translationX == 0.0f && output.cumulative.translationY == 0.0f && scale == 1.0f &&
        !p->m_fManipulating)
    {
        p->OnRefused();
        return;
    }
    const float sx = static_cast<float>(p->m_rgPixels[0]), sy = static_cast<float>(p->m_rgPixels[2]);
    const float rgCenter[] = {static_cast<float>(output.x * p->m_rgPixels[0] + p->m_rgPixels[1]),
                              static_cast<float>(output.y * p->m_rgPixels[2] + p->m_rgPixels[3])};
    const float rgVelocity[] = {output.velocity.x * sx, output.velocity.y * sy};
    const UINT rail = output.railsState != c_railsStateRailed        ? 0
                      : output.cumulative.translationX != 0.0f ? 1
                                                               : 2;
    p->OnMovement(Microseconds(p->m_info.performanceCount), output.delta.translationX * sx, output.delta.translationY * sy,
                  scale, rgCenter, rgVelocity, output.velocity.expansion, rail);
}

// 19041's CInteractionContextWrapper::UpdateMouseWheelParameters (0x1802312C8): a notch moves by a twentieth of the
// monitor a line.
void InteractionInput::ProcessWheel(const PointerInfo &info, UINT id)
{
    InteractionInput *p = Find(id);
    if (!p)
        return;
    p->Configure(true);
    MONITORINFO monitor = {sizeof(monitor)};
    if (p->m_hWheel && GetMonitorInfoW(MonitorFromPoint(info.ptPixelLocation, MONITOR_DEFAULTTONEAREST), &monitor))
    {
        const float cx = static_cast<float>(monitor.rcMonitor.right - monitor.rcMonitor.left);
        const float cy = static_cast<float>(monitor.rcMonitor.bottom - monitor.rcMonitor.top);
        // MOUSE_WHEEL_PARAMETER_CHAR_TRANSLATION_X, ..Y, PAGE_TRANSLATION_X, ..Y.
        const struct { UINT parameter; float value; } rg[] = {{1, cx * 0.05f}, {2, cy * 0.05f}, {5, cx}, {6, cy}};
        for (const auto &parameter : rg)
        {
            PLATFORM_CALL(SetMouseWheelParameterInteractionContext, PFN_SetMouseWheelParameterInteractionContext)
            (p->m_hWheel, parameter.parameter, parameter.value);
        }
        p->Feed(info, true);
    }
    p->Release();
}

// 19041's CManipulationContext::OnNewContact (0x180234C08), OnContactDepart (0x180234744): win32k lets the application
// give the contact away (TryRedirectForManipulation) once it is told the interaction.
bool InteractionInput::ProcessContact(const PointerInfo &info, UINT id, PFN_SetTarget pfnSetTarget)
{
    UINT i = 0;
    while (i < s_cContacts && s_rgContacts[i].pointerId != info.pointerId)
        ++i;
    PFN_NtDCompositionUpdatePointerCapture pfnCapture =
        PLATFORM_CALL(NtDCompositionUpdatePointerCapture, PFN_NtDCompositionUpdatePointerCapture);
    if (i == s_cContacts)
    {
        InteractionInput *p = (info.pointerFlags & c_pointerFlagDown) && i < c_maxContacts ? Find(id) : nullptr;
        if (!p)
            return false;
        const Contact contact = {info.pointerId, p, DragRegions::DuplicateInteractionSink(id), info};
        s_rgContacts[s_cContacts++] = contact;
        const bool fFirst = !p->m_cDown;
        p->OnContactDown(info.pointerId, info.pointerType == c_pointerTypePen ? MilInteractionInput::Pen
                                                                              : MilInteractionInput::Touch);
        if (fFirst)
        {
            RECT rcDevice = {}, rcDisplay = {};
            PFN_GetPointerDeviceRects pfnGetRects = PLATFORM_CALL(GetPointerDeviceRects, PFN_GetPointerDeviceRects);
            p->m_rgPixels[0] = p->m_rgPixels[2] = 1.0;
            p->m_rgPixels[1] = p->m_rgPixels[3] = 0.0;
            if (pfnGetRects && pfnGetRects(info.sourceDevice, &rcDevice, &rcDisplay) &&
                rcDevice.right > rcDevice.left && rcDevice.bottom > rcDevice.top)
            {
                p->m_rgPixels[0] = double(rcDisplay.right - rcDisplay.left) / (rcDevice.right - rcDevice.left);
                p->m_rgPixels[1] = rcDisplay.left - rcDevice.left * p->m_rgPixels[0];
                p->m_rgPixels[2] = double(rcDisplay.bottom - rcDisplay.top) / (rcDevice.bottom - rcDevice.top);
                p->m_rgPixels[3] = rcDisplay.top - rcDevice.top * p->m_rgPixels[2];
            }
            p->Configure(false);
        }
        pfnCapture(p->m_processId, info.pointerId);
    }
    const Contact contact = s_rgContacts[i];
    contact.pInput->Feed(info, false);
    const bool fGone = (info.pointerFlags & c_pointerFlagsGone) != 0;
    if (fGone)
        contact.pInput->OnContactUp(info.pointerId);
    pfnSetTarget(info, contact.pInput->IsTaken() ? nullptr : contact.hSink);
    if (fGone)
    {
        pfnCapture(0, info.pointerId);
        s_rgContacts[i] = s_rgContacts[--s_cContacts];
        if (contact.hSink)
            CloseHandle(contact.hSink);
        contact.pInput->Release();
    }
    return true;
}
