#pragma once

// The remote display device, faked on both sides (docs/plan.md, "Testing"): the original's imports
// (OrigRdsdwmdr::SetImport) and this executable's (rdsdwmdr_core calls through this executable's import table, and
// through the platform layer's slots for gdi32's ordinals). What reaches the device goes into an ordered trace in a
// form both sides produce alike (DCs, pens and regions by what they are, not by handle), so one script runs on both and
// the traces are compared. Modelled on ../dwmapi/tests/Fakes.h.
//
// What the fakes stand in for: the display device's DCs (CreateDCW, gdi32 #2000 CreateDCExW) and everything drawn into
// them (BitBlt, SelectClipRgn, SelectObject, Polyline, MoveToEx, LineTo, DeleteDC), the escapes (ExtEscape), gdi32
// #1014 DwmCreatedBitmapRemotingOutput, the display devices (EnumDisplayDevicesW), the WinStations key and, for
// Windows 7's path only, the desktops (OpenInputDesktop, GetThreadDesktop, GetUserObjectInformationW, CloseDesktop: not
// traced). Memory DCs,
// DIB sections, pens and regions are real; CreateCompatibleDC and CreateDIBSection are traced on their way through.

#include <windows.h>

namespace Fakes
{
    void Reset();
    void Add(const char *pszFormat, ...);
    const char *Text();

    // What the fakes answer. ResetScript() restores the defaults: one display device, \\.\DISPLAY1 "RDPUDD Chained
    // DD"; every escape succeeds; no registry values; DCs can be created.
    struct Script
    {
        const wchar_t *pszDeviceString;     // the string of \\.\DISPLAY1 (a second device, \\.\DISPLAY2, is a GPU's)
        int rgiEscapeResults[8];            // the results of the first cScriptedEscapes escapes (then 1)
        int cScriptedEscapes;
        int cEscapes;                       // escapes so far
        bool fFrameInterval;
        DWORD dwFrameInterval;
        bool fRenderingFlags;
        DWORD dwRenderingFlags;
        bool fFailDisplayDC;                // CreateDCExW and CreateDCW fail with ERROR_NOT_ENOUGH_MEMORY
        const wchar_t *pszInputDesktop;     // the input desktop's name (Windows 7's Platform::ShowsComposedDesktop;
                                            // the calling thread's is "Default"); nullptr: OpenInputDesktop fails
    };
    Script &GetScript();
    void ResetScript();

    // Points the imports of both sides at the fakes. Again after Platform::SetOsBuildForTests, which forgets the
    // platform layer's slots.
    void Install();

    // Runs fnOrig and fnOurs, each from an empty trace and the script's current state, and fails the test if the
    // traces differ.
    bool SameTrace(const char *pszTest, void (*fnOrig)(void *), void (*fnOurs)(void *), void *pv);

    template <typename TOrig, typename TOurs>
    bool CompareTraces(const char *pszTest, TOrig orig, TOurs ours)
    {
        struct Both
        {
            TOrig *pOrig;
            TOurs *pOurs;
        } both = {&orig, &ours};
        return SameTrace(
            pszTest, [](void *pv) { (*static_cast<Both *>(pv)->pOrig)(); },
            [](void *pv) { (*static_cast<Both *>(pv)->pOurs)(); }, &both);
    }
}
