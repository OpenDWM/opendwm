#pragma once

// The escapes to 10240's remote display driver (docs/RdsDWMDirectDriverIO.md, docs/rdsdwmdr.md §3). One per process,
// owned by the update processor.
//
// The original is a COM object (CTSUnknown, IRdsDWMDirectDriverIO, 0xB8 bytes) whose start of frame also takes an HDC
// and a timestamp it never sends; here it is a plain class with what the escapes need.

#include <windows.h>

// The probe mode of a start of frame (_RDSDWMDR_DRIVER_IO_PROBE_MODE_ENUM).
enum RdsDWMDirectProbeMode
{
    ProbeNone = 0,
    ProbeCheckReconnect = 1,    // every start of frame: the driver fails it when the session was reconnected
    ProbeAckReconnect = 2,      // the start of frame sent again after that failure
};

// Escape 0x101C's frame messages, 36 bytes (version 1).
#pragma pack(push, 4)
struct RdsDWMDirectFrameEscape
{
    DWORD cb;           // +0x00 36
    DWORD dwMagic;      // +0x04 0x8FAF5E92
    DWORD dwVersion;    // +0x08 1
    DWORD dwType;       // +0x0C 1: start of frame, 0: end of frame
    DWORD iFrame;       // +0x10 the frame number (1 for the first frame)
    DWORD dwProbeMode;  // +0x14 start: RdsDWMDirectProbeMode; end: 0
    DWORD dwValue;      // +0x18 start: 1; end: the caller's (always 1; meaning not known)
    ULONGLONG qwValue;  // +0x1C start: 0; end: the handle of the DWM's display DC
};
#pragma pack(pop)
static_assert(sizeof(RdsDWMDirectFrameEscape) == 36, "RdsDWMDirectFrameEscape");

const DWORD c_dwFrameEscapeMagic = 0x8FAF5E92;

class RdsDWMDirectDriverIO
{
public:
    RdsDWMDirectDriverIO();

    // Finds the remote display device (GetRDPMirrorDeviceName).
    HRESULT Initialize();

    HRESULT SendGfxStartOfFrame(UINT iFrame, RdsDWMDirectProbeMode mode);
    HRESULT SendGfxEndOfFrame(HDC hdc, UINT iFrame, int iValue);

private:
    WCHAR m_szDevice[64];   // original +0x30
};
