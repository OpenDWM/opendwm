// Globals.md section 5: the ETW event descriptors and template writers of Microsoft-Windows-Dwm-Udwm.

#include "UdwmEtw.h"

extern "C" ULONG NTAPI EtwEventWrite(REGHANDLE RegHandle, PCEVENT_DESCRIPTOR EventDescriptor, ULONG UserDataCount,
                                     PEVENT_DATA_DESCRIPTOR UserData);

// 0x7FF72FEA1B8 Microsoft_Windows_Dwm_Udwm_Provider_Context (registered by DllMain, dllmain.cpp)
MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Udwm_Provider_Context;
// 0x7FF72FEA1E8 Microsoft_Windows_Dwm_UdwmHandle
REGHANDLE Microsoft_Windows_Dwm_UdwmHandle;

// { Id, Version, Channel, Level, Opcode, Task, Keyword }, read from the binary.
#define UDWM_EVENT(name, id, opcode, task) \
    extern const EVENT_DESCRIPTOR name = { id, 0, 16, 4, opcode, task, 0x8000000000000001ULL }

UDWM_EVENT(UdwmAllAnimationFinished_Info, 5013, 0, 5008);                   // 0x7FF72FE3810
UDWM_EVENT(UdwmStartup_Info, 5000, 0, 5000);                                // 0x7FF72FE43B8
UDWM_EVENT(UdwmShutdownMessage_Info, 5001, 0, 5001);                        // 0x7FF72FE43C8
UDWM_EVENT(UdwmAnimation_Start, 5002, 1, 5002);                             // 0x7FF72FE43D8
UDWM_EVENT(UdwmAnimation_Stop, 5003, 2, 5002);                              // 0x7FF72FE43E8
UDWM_EVENT(UdwmAnimation_Info, 5004, 0, 5002);                              // 0x7FF72FE43F8
UDWM_EVENT(UdwmManageIconicThumbnail_Info, 5005, 0, 5003);                  // 0x7FF72FE4408
UDWM_EVENT(UdwmSelectIconicRepresentation_Info, 5006, 0, 5004);             // 0x7FF72FE4418
UDWM_EVENT(UdwmProcessSetIconicThumbnail_Start, 5007, 1, 5005);             // 0x7FF72FE4428
UDWM_EVENT(UdwmProcessSetIconicThumbnail_Stop, 5008, 2, 5005);              // 0x7FF72FE4438
UDWM_EVENT(UdwmLivePreviewAnimation_Start, 5011, 1, 5007);                  // 0x7FF72FE4448
UDWM_EVENT(UdwmLivePreviewAnimation_Stop, 5012, 2, 5007);                   // 0x7FF72FE4458
UDWM_EVENT(UdwmProcessSetIconicLivePreviewBitmap_Start, 5014, 1, 5009);     // 0x7FF72FE4468
UDWM_EVENT(UdwmProcessSetIconicLivePreviewBitmap_Stop, 5015, 2, 5009);      // 0x7FF72FE4478
UDWM_EVENT(UdwmProcessInvalidateIconicBitmaps_Start, 5016, 1, 5010);        // 0x7FF72FE4488
UDWM_EVENT(UdwmProcessInvalidateIconicBitmaps_Stop, 5017, 2, 5010);         // 0x7FF72FE4498
UDWM_EVENT(UdwmGlassSheetAnimation_Start, 5018, 1, 5011);                   // 0x7FF72FE44A8
UDWM_EVENT(UdwmGlassSheetAnimation_Update, 5019, 0, 5011);                  // 0x7FF72FE44B8
UDWM_EVENT(UdwmGlassSheetAnimation_End, 5020, 2, 5011);                     // 0x7FF72FE44C8
UDWM_EVENT(UdwmRippleAnimation_Start, 5021, 0, 5012);                       // 0x7FF72FE44D8
UDWM_EVENT(UdwmRippleAnimation_End, 5022, 0, 5012);                         // 0x7FF72FE44E8
UDWM_EVENT(UdwmGlassSheetFadeOut_Start, 5023, 0, 5013);                     // 0x7FF72FE44F8
UDWM_EVENT(UdwmGlassSheetFadeOut_End, 5024, 0, 5013);                       // 0x7FF72FE4508

// 0x7FF72FE4358: the PerfTrack event has its own keyword bit (0x0001000000000000).
extern const EVENT_DESCRIPTOR PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info =
    { 10000, 0, 16, 4, 0, 10000, 0x8001000000000001ULL };

// 0x7FF72FD0F3C TemplateEventDescriptor
ULONG TemplateEventDescriptor(const EVENT_DESCRIPTOR *pDesc)
{
    return EtwEventWrite(Microsoft_Windows_Dwm_UdwmHandle, pDesc, 0, nullptr);
}

// 0x7FF72FC28BC Template_q (the binary bakes in its only descriptor, the PerfTrack event)
ULONG Template_q(const EVENT_DESCRIPTOR *pDesc, UINT q)
{
    EVENT_DATA_DESCRIPTOR data[1];
    EventDataDescCreate(&data[0], &q, sizeof(q));
    return EtwEventWrite(Microsoft_Windows_Dwm_UdwmHandle, pDesc, 1, data);
}

// 0x7FF72FDB274 Template_p
ULONG Template_p(const EVENT_DESCRIPTOR *pDesc, const void *p)
{
    EVENT_DATA_DESCRIPTOR data[1];
    EventDataDescCreate(&data[0], &p, sizeof(p));
    return EtwEventWrite(Microsoft_Windows_Dwm_UdwmHandle, pDesc, 1, data);
}

// 0x7FF72FD12BC Template_qp
ULONG Template_qp(const EVENT_DESCRIPTOR *pDesc, UINT q, const void *p)
{
    EVENT_DATA_DESCRIPTOR data[2];
    EventDataDescCreate(&data[0], &q, sizeof(q));
    EventDataDescCreate(&data[1], &p, sizeof(p));
    return EtwEventWrite(Microsoft_Windows_Dwm_UdwmHandle, pDesc, 2, data);
}

// 0x7FF72FD1C5C Template_qqqgg (the binary bakes in UdwmStartup_Info and q3 = 1)
ULONG Template_qqqgg(const EVENT_DESCRIPTOR *pDesc, UINT q1, UINT q2, UINT q3, double g1, double g2)
{
    EVENT_DATA_DESCRIPTOR data[5];
    EventDataDescCreate(&data[0], &q1, sizeof(q1));
    EventDataDescCreate(&data[1], &q2, sizeof(q2));
    EventDataDescCreate(&data[2], &q3, sizeof(q3));
    EventDataDescCreate(&data[3], &g1, sizeof(g1));
    EventDataDescCreate(&data[4], &g2, sizeof(g2));
    return EtwEventWrite(Microsoft_Windows_Dwm_UdwmHandle, pDesc, 5, data);
}

// 0x7FF72FDDC6C Template_dddd (the binary bakes in UdwmGlassSheetAnimation_End)
ULONG Template_dddd(const EVENT_DESCRIPTOR *pDesc, INT d1, INT d2, INT d3, INT d4)
{
    EVENT_DATA_DESCRIPTOR data[4];
    EventDataDescCreate(&data[0], &d1, sizeof(d1));
    EventDataDescCreate(&data[1], &d2, sizeof(d2));
    EventDataDescCreate(&data[2], &d3, sizeof(d3));
    EventDataDescCreate(&data[3], &d4, sizeof(d4));
    return EtwEventWrite(Microsoft_Windows_Dwm_UdwmHandle, pDesc, 4, data);
}
