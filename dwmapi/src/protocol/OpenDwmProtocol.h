#pragma once

// PROTOCOL: the OpenDWM protocol version (docs/protocol.md). Our dwmapi.dll says which version of the session port's
// language it speaks when it connects, and our dwm.exe answers with the version it will speak on that connection, so
// that either end can tell an OpenDWM peer from Windows' own, and one version of ours from another.
//
// Copy of the same file in dwm and dwmapi (the projects share no source); keep them identical. The superbuild's
// protocol_header test compares them.

#include <windows.h>
#include <string.h>

namespace OpenDwmProtocol
{
// The version this build speaks, <major>.<minor>, 16 bits each. A change that a peer of the same major and a lower
// minor still works with (a request it never sends, a field it never reads) raises the minor, up to 65535; any other
// change raises the major and resets the minor. docs/protocol.md lists every version.
//   1.0  Windows 7's session port language (dwm.md section 4), unchanged.
//   1.1  + OpenDWM's 0x4F000014 QueryWindowThumbnailSourceSize and 0x4F000016 UpdateSharedVirtualDesktopVisual
//        (10240's DwmpQueryWindowThumbnailSourceSize and DwmpUpdateSharedVirtualDesktopVisual, docs/dcomp-plan.md D5).
//   1.2  + OpenDWM's 0x4F00001A Flip3DPolicyChange: DWMWA_FLIP3D_POLICY, kept in a window property on every build.
//   1.3  + OpenDWM's 0x4F00001B UpdateAccentBlurRect (10240's DwmpUpdateAccentBlurRect, docs/accent-plan.md).
//   1.4  + OpenDWM's 0x4F00001C BeginTransition and 0x4F00001D EndTransition (10240's DwmpBeginTransitionRequest*
//        and DwmpEndTransitionRequest, docs/dwmapi-stubs-plan.md section 3.2).
//   1.5  + OpenDWM's 0x4F00001F EnableDDASupport, 0x4F000020 TransitionBitmap, 0x4F000021 SetImmersiveIconicColor
//        and 0x4F000022 SetImmersiveIconicNotifyWindow (10240's DwmpEnableDDASupport, DwmpTransitionBitmap and the
//        two DwmpSetImmersiveIconic*), and Windows 7's 0x4000003E SetIconicThumbnail from the shell for an immersive
//        window (docs/dwmapi-stubs-plan.md section 3.4).
//   1.6  After Windows 7, 0x40000027 SetColorizationParameters: the client has saved the parameters for its user, and the
//        DWM reads the signed-in user's again. With dwFlags they were not saved: the DWM takes the message's five colour
//        values. The DWM saves nothing.
const USHORT c_wMajor = 1;
const USHORT c_wMinor = 6;

// The first minor of major 1 with each message a client may send only to a DWM that speaks it.
const USHORT c_wMinorSharedVisuals = 1;     // 0x4F000014, 0x4F000016
const USHORT c_wMinorFlip3DPolicy = 2;      // 0x4F00001A
const USHORT c_wMinorAccentBlurRect = 3;    // 0x4F00001B
const USHORT c_wMinorTransitions = 4;       // 0x4F00001C, 0x4F00001D
const USHORT c_wMinorEnableDDASupport = 5;  // 0x4F00001F
const USHORT c_wMinorTransitionBitmap = 5;  // 0x4F000020
const USHORT c_wMinorImmersiveIconic = 5;   // 0x4F000021, 0x4F000022, 0x4000003E from the shell

// The connection information of NtConnectPort, both ways. The client sends a hello with c_dwClientMagic and its
// version. Our DWM refuses a major it does not speak; otherwise it writes c_dwServerMagic and the version of the
// connection over the hello and accepts, and the kernel copies that back into the client's buffer (after a refusal the
// client's buffer is as it was). A DWM that knows nothing of this (Windows' own) leaves the client's bytes as they were.
// A later minor may append fields: each end reads the fields it knows.
struct HELLO
{
    DWORD dwMagic;      // +0x00
    USHORT wMajor;      // +0x04
    USHORT wMinor;      // +0x06
};
static_assert(sizeof(HELLO) == 8, "HELLO layout");

const DWORD c_dwClientMagic = 0x4357444F;   // "ODWC"
const DWORD c_dwServerMagic = 0x5357444F;   // "ODWS"

// The majors this build can speak.
inline bool IsMajorSupported(USHORT wMajor)
{
    return wMajor == c_wMajor;
}

// Reads a hello with dwMagic from connection information; false when there is none.
inline bool ReadHello(const void *pvInfo, ULONG cbInfo, DWORD dwMagic, HELLO *pHello)
{
    if (!pvInfo || cbInfo < sizeof(HELLO))
        return false;
    memcpy(pHello, pvInfo, sizeof(HELLO));
    return pHello->dwMagic == dwMagic;
}

// The server's answer to the hello of a client whose major it speaks: the version both ends use on the connection,
// which is that major and the lower of the two minors.
inline HELLO AnswerHello(const HELLO &client)
{
    HELLO answer = {c_dwServerMagic, client.wMajor, client.wMinor < c_wMinor ? client.wMinor : c_wMinor};
    return answer;
}
}
