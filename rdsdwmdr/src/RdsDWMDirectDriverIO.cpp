// The escapes to the remote display driver (RdsDWMDirectDriverIO.h).

#include "RdsDWMDirectDriverIO.h"

#include "Globals.h"

#include <string.h>

// 0x180004FB8 RdsDwmDirectDriverIO_CreateInstance (the object's fields)
RdsDWMDirectDriverIO::RdsDWMDirectDriverIO()
{
    m_szDevice[0] = 0;
}

// 0x180004EB0 RdsDWMDirectDriverIO::Initialize
HRESULT RdsDWMDirectDriverIO::Initialize()
{
    return GetRDPMirrorDeviceName(m_szDevice, ARRAYSIZE(m_szDevice));
}

// 0x180004230 RdsDWMDirectDriverIO::SendGfxStartOfFrame
// A probe mode other than the three is sent as ProbeNone.
HRESULT RdsDWMDirectDriverIO::SendGfxStartOfFrame(UINT iFrame, RdsDWMDirectProbeMode mode)
{
    RdsDWMDirectFrameEscape escape;
    ZeroMemory(&escape, sizeof(escape));
    escape.cb = sizeof(escape);
    escape.dwMagic = c_dwFrameEscapeMagic;
    escape.dwVersion = 1;
    escape.dwType = 1;
    escape.iFrame = iFrame;
    escape.dwProbeMode = (mode == ProbeCheckReconnect || mode == ProbeAckReconnect) ? mode : ProbeNone;
    escape.dwValue = 1;
    return SendToDisplayDriverEx(sizeof(escape), &escape, m_szDevice);
}

// 0x180004440 RdsDWMDirectDriverIO::SendGfxEndOfFrame
HRESULT RdsDWMDirectDriverIO::SendGfxEndOfFrame(HDC hdc, UINT iFrame, int iValue)
{
    RdsDWMDirectFrameEscape escape;
    ZeroMemory(&escape, sizeof(escape));
    escape.cb = sizeof(escape);
    escape.dwMagic = c_dwFrameEscapeMagic;
    escape.dwVersion = 1;
    escape.dwType = 0;
    escape.iFrame = iFrame;
    escape.dwValue = static_cast<DWORD>(iValue);
    escape.qwValue = reinterpret_cast<ULONGLONG>(hdc);
    return SendToDisplayDriverEx(sizeof(escape), &escape, m_szDevice);
}
