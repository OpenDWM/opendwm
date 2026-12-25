#pragma once

// Globals.md section 5: the Microsoft-Windows-Dwm-Udwm ETW events (manifest-generated writers). Every event is
// level 4 (information), channel 16, keyword 0x8000000000000001; the writers check the provider's enable state
// first, like the generated EventWrite* macros.

#include "udwm.h"
#include <evntprov.h>
#include <evntrace.h>

// Manifest-generated ETW provider state (MCGEN_TRACE_CONTEXT layout).
struct MCGEN_TRACE_CONTEXT
{
    TRACEHANDLE RegistrationHandle;
    TRACEHANDLE Logger;
    ULONGLONG MatchAnyKeyword;      // +0x10
    ULONGLONG MatchAllKeyword;      // +0x18
    ULONG Flags;
    ULONG IsEnabled;                // +0x24
    UCHAR Level;                    // +0x28
    UCHAR Reserve;
    USHORT EnableBitsCount;
    PULONG EnableBitMask;
};

// 0x7FF72FEA1B8 Microsoft_Windows_Dwm_Udwm_Provider_Context
extern MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Udwm_Provider_Context;
// 0x7FF72FEA1E8 Microsoft_Windows_Dwm_UdwmHandle
extern REGHANDLE Microsoft_Windows_Dwm_UdwmHandle;

// The event descriptors (.rdata, 0x7FF72FE3810 and 0x7FF72FE4358..0x7FF72FE4508).
extern const EVENT_DESCRIPTOR UdwmStartup_Info;
extern const EVENT_DESCRIPTOR UdwmShutdownMessage_Info;
extern const EVENT_DESCRIPTOR UdwmAnimation_Start;
extern const EVENT_DESCRIPTOR UdwmAnimation_Stop;
extern const EVENT_DESCRIPTOR UdwmAnimation_Info;
extern const EVENT_DESCRIPTOR UdwmManageIconicThumbnail_Info;
extern const EVENT_DESCRIPTOR UdwmSelectIconicRepresentation_Info;
extern const EVENT_DESCRIPTOR UdwmProcessSetIconicThumbnail_Start;
extern const EVENT_DESCRIPTOR UdwmProcessSetIconicThumbnail_Stop;
extern const EVENT_DESCRIPTOR UdwmLivePreviewAnimation_Start;
extern const EVENT_DESCRIPTOR UdwmLivePreviewAnimation_Stop;
extern const EVENT_DESCRIPTOR UdwmAllAnimationFinished_Info;
extern const EVENT_DESCRIPTOR UdwmProcessSetIconicLivePreviewBitmap_Start;
extern const EVENT_DESCRIPTOR UdwmProcessSetIconicLivePreviewBitmap_Stop;
extern const EVENT_DESCRIPTOR UdwmProcessInvalidateIconicBitmaps_Start;
extern const EVENT_DESCRIPTOR UdwmProcessInvalidateIconicBitmaps_Stop;
extern const EVENT_DESCRIPTOR UdwmGlassSheetAnimation_Start;
extern const EVENT_DESCRIPTOR UdwmGlassSheetAnimation_Update;
extern const EVENT_DESCRIPTOR UdwmGlassSheetAnimation_End;
extern const EVENT_DESCRIPTOR UdwmRippleAnimation_Start;
extern const EVENT_DESCRIPTOR UdwmRippleAnimation_End;
extern const EVENT_DESCRIPTOR UdwmGlassSheetFadeOut_Start;
extern const EVENT_DESCRIPTOR UdwmGlassSheetFadeOut_End;
extern const EVENT_DESCRIPTOR PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info;

// ntdll: is any session listening for this event (used once, by CDesktopManager's animation loop).
extern "C" BOOLEAN NTAPI EtwEventEnabled(REGHANDLE RegHandle, PCEVENT_DESCRIPTOR EventDescriptor);

// MCGEN_ENABLE_CHECK: a session enabled the provider at the event's level and keywords.
inline bool McGenEventEnabled(const EVENT_DESCRIPTOR &desc)
{
    const MCGEN_TRACE_CONTEXT &ctx = Microsoft_Windows_Dwm_Udwm_Provider_Context;
    return ctx.IsEnabled && (ctx.Level >= desc.Level || ctx.Level == 0)
        && (ctx.MatchAnyKeyword & desc.Keyword) != 0
        && (ctx.MatchAllKeyword & desc.Keyword) == ctx.MatchAllKeyword;
}

// The template writers (Globals.md section 5); call them only when McGenEventEnabled is true.
ULONG TemplateEventDescriptor(const EVENT_DESCRIPTOR *pDesc);
ULONG Template_q(const EVENT_DESCRIPTOR *pDesc, UINT q);
ULONG Template_p(const EVENT_DESCRIPTOR *pDesc, const void *p);
ULONG Template_qp(const EVENT_DESCRIPTOR *pDesc, UINT q, const void *p);
ULONG Template_qqqgg(const EVENT_DESCRIPTOR *pDesc, UINT q1, UINT q2, UINT q3, double g1, double g2);
ULONG Template_dddd(const EVENT_DESCRIPTOR *pDesc, INT d1, INT d2, INT d3, INT d4);

// ---- Event helpers used by the call sites ----

inline void EtwDescriptorEvent(const EVENT_DESCRIPTOR &desc)
{
    if (McGenEventEnabled(desc))
        TemplateEventDescriptor(&desc);
}

// UdwmAnimation_Start / _Stop: the animation id (a caption button: 7; a window transition: its
// CTopLevelWindow3D::CurrentAnimationType, 1..4; Flip3D: see CFlip3D) and a context pointer (the window's HWND
// for transitions).
enum UdwmAnimationId : UINT
{
    UdwmAnimationCaptionButton = 7,
};

inline void EtwAnimationStart(UINT id, const void *pContext = nullptr)
{
    if (McGenEventEnabled(UdwmAnimation_Start))
        Template_qp(&UdwmAnimation_Start, id, pContext);
}
inline void EtwAnimationStop(UINT id, const void *pContext = nullptr)
{
    if (McGenEventEnabled(UdwmAnimation_Stop))
        Template_qp(&UdwmAnimation_Stop, id, pContext);
}

// UdwmManageIconicThumbnail_Info (Template_qp): 0 accepted, 1 rejected, 2 cleared, 3 requested.
inline void EtwManageIconicThumbnail(UINT op, HWND hwnd)
{
    if (McGenEventEnabled(UdwmManageIconicThumbnail_Info))
        Template_qp(&UdwmManageIconicThumbnail_Info, op, hwnd);
}

// UdwmSelectIconicRepresentation_Info (Template_qp): 4 icon, 5 waiting, 6 bitmap.
inline void EtwSelectIconicRepresentation(UINT op, HWND hwnd)
{
    if (McGenEventEnabled(UdwmSelectIconicRepresentation_Info))
        Template_qp(&UdwmSelectIconicRepresentation_Info, op, hwnd);
}

// The UdwmProcess*_Start / _Stop pairs around the iconic-bitmap DWM messages (Template_p, the window).
inline void EtwHwndEvent(const EVENT_DESCRIPTOR &desc, HWND hwnd)
{
    if (McGenEventEnabled(desc))
        Template_p(&desc, hwnd);
}
