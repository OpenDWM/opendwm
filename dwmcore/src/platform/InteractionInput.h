#pragma once

// PORT10: a user's input for 19041's interaction trackers (docs/CMilInteractionTrackerDuce.md). Not in Windows 7's
// dwmcore.
//
// A visual with an interaction (CMilInteractionDuce, VisualInteractionSource) that a tracker listens to moves the
// tracker. win32k's hit test names the interaction (MilInput_HitTestInteraction), and the pointer's frames then reach
// the Master Input Thread (MitInput.cpp, 19041's manipulation thread), which gives them to Windows' own recognizer
// (ninput.dll's InteractionContext, as 19041's CInteractionContextWrapper does). What it makes of them is added up here
// until the tracker takes it, once a frame, on the composition thread.
//
// - The wheel moves the tracker at once.
// - A contact stays the application's until it gives it away (TryRedirectForManipulation: Capture); then the window
//   hears no more of it once it moves something. It may give it to several nested visuals: the contact is still the
//   innermost one's, the one the hit test named, and the trackers share its movement
//   (CMilInteractionTrackerDuce::ShareContact).

#include <windows.h>

class CComposition;

class InteractionInput
{
public:
    // The input thread's pointer records (the SDK's POINTER_INFO, which needs Windows 8's headers).
    struct PointerInfo
    {
        DWORD pointerType;
        UINT pointerId;
        UINT frameId;
        DWORD pointerFlags;
        HANDLE sourceDevice;
        HWND hwndTarget;
        POINT ptPixelLocation, ptHimetricLocation, ptPixelLocationRaw, ptHimetricLocationRaw;
        DWORD dwTime;
        UINT historyCount;
        INT InputData;
        DWORD dwKeyStates;
        UINT64 performanceCount;
        DWORD buttonChangeType;
    };
    // The screen to the interaction's visual: x' = x[0] x + x[1] y + x[2].
    struct Transform
    {
        double x[3], y[3];
    };
    // What the user did since the last Take, on the screen, as the fingers move. Velocities a millisecond.
    struct Motion
    {
        UINT input;             // the contact's MilInteractionInput
        UINT rail;              // the only axis the contact moves along: 1 x, 2 y; 0: both
        bool fContact;          // a contact given to the interaction is down
        bool fManipulating;     // and it moves something, not a tap
        bool fEnded;            // the last one went up
        bool fRefused;          // what it did moves nothing the interaction looks for: it stays the window's
        float rgTranslation[2];
        float scale;
        float rgCenter[2];
        float rgVelocity[2];
        float scaleVelocity;
        bool fWheel;
        float rgWheelTranslation[2];
        float wheelScale;
        float rgWheelCenter[2];
    };

    explicit InteractionInput(CComposition *pComposition);
    void AddRef() { InterlockedIncrement(&m_cRef); }
    void Release();

    // ---- The composition thread's
    void Close();               // the interaction goes: nothing reaches it, and it wakes nobody
    void SetId(UINT id);
    void SetProcess(UINT processId) { m_processId = processId; }
    void SetConfiguration(UINT input, UINT flags);      // MilInteractionInput
    void SetRails(bool fX, bool fY);
    // MILCMD_INTERACTION_CAPTURE, of a contact of this one, for pBy: itself, or one around it. false: it is not.
    bool Capture(UINT pointerId, UINT64 time, InteractionInput *pBy);
    // false: nothing happened, and no contact is down.
    bool Take(Motion *pMotion);

    // ---- The input thread's
    static InteractionInput *Find(UINT id);             // a reference, or nullptr
    static void ProcessWheel(const PointerInfo &info, UINT id);
    // A frame of a contact; false: it is no interaction's. Then *phTarget is the input sink of the window that hears it,
    // or nullptr: none does.
    typedef void (*PFN_SetTarget)(const PointerInfo &info, HANDLE hTarget);
    static bool ProcessContact(const PointerInfo &info, UINT id, PFN_SetTarget pfnSetTarget);

    // The steps of both, and the tests'. A contact's movement at a time in microseconds.
    void OnContactDown(UINT pointerId, UINT input);
    void OnContactUp(UINT pointerId);
    void OnMovement(UINT64 time, float x, float y, float scale, const float *pCenter, const float *pVelocity,
                    float scaleVelocity, UINT rail);
    void OnRefused();
    void OnWheel(float x, float y, float scale, const float *pCenter);
    bool IsTaken();             // given to the interaction, and moves something

    static const UINT c_maxContacts = 10;

private:
    // Of a contact that is not the interaction's yet.
    struct Movement
    {
        UINT64 time;
        float rgTranslation[2];
        float scale;
    };
    static const UINT c_maxMovements = 64;

    ~InteractionInput();
    void Wake();
    void Configure(bool fWheel);
    void Reconfigure(const PointerInfo &info);
    void Feed(const PointerInfo &info, bool fWheel);
    static void CALLBACK OnOutput(void *pvThis, const void *pvOutput);

    volatile LONG m_cRef;
    SRWLOCK m_lock;                     // what both threads use
    CComposition *m_pComposition;       // no reference; Close clears it
    UINT m_id;
    volatile UINT m_processId;          // the application's: win32k lets it capture the contacts
    InteractionInput *m_pNext;          // of the ones with an id
    UINT m_rgFlags[6];                  // by MilInteractionInput
    bool m_rgfRails[2];
    Motion m_motion;
    UINT m_rgContacts[c_maxContacts];   // the pointers that went down since none was
    UINT m_cContacts;
    UINT m_cDown;
    bool m_fCaptured;
    UINT m_capturedFlags;               // of all that captured it, for the contact's input
    bool m_fManipulating;
    Movement m_rgMovements[c_maxMovements];
    UINT m_cMovements;

    // The input thread's alone.
    void *m_hContacts, *m_hWheel;       // InteractionContexts
    bool m_fFeedingWheel;
    UINT m_contactFlags;                // what m_hContacts looks for
    PointerInfo m_info;                 // the one that is processed
    double m_rgPixels[4];               // the device's units to the screen: x' = [0] x + [1], y' = [2] y + [3]
};
