#pragma once

// The frame protocol of the process's remote surfaces (docs/RdsDWMDirectUpdateProcessor.md): one per process
// (g_Processor), shared by every DWMIndirect, used only where the build has frame escapes (Platform::HasFrameEscapes).
//
// The original also keeps RemoteApp's window contexts and two connection properties (a GUID for its traces, and
// whether the client takes HiDef RemoteApp), which only RemoteApp and tracing read (../docs/rdp-plan.md D2): not here.

#include <windows.h>

class RdsDWMDirectDriverIO;

class RdsDWMDirectUpdateProcessor
{
public:
    // The process's processor with one more reference, its driver IO created if needed; nullptr (and the error) when the
    // remote display device cannot be found. Release once per successful Acquire.
    static HRESULT Acquire(RdsDWMDirectUpdateProcessor **ppProcessor);
    void Release();

    // The DCs of the surface being updated: its memory DC and its display DC (the latter goes into the end of frame).
    void SetUpdateContext(HDC hdcMem, HDC hdcDisplay);

    // The start of the next frame. *pfReconnect is TRUE when the driver refused it as a reconnected session's, in which
    // case the start was sent again, acknowledging the reconnect, and the caller must send the whole surface.
    HRESULT SendMonitorStartOfFrame(BOOL *pfReconnect);
    void SendMonitorEndOfFrame();

private:
    HRESULT Initialize();
    void Terminate();

    RdsDWMDirectDriverIO *m_pDriverIO;      // original +0x28
    HDC m_hdcMem;                           // original +0x30
    HDC m_hdcDisplay;                       // original +0x38
    UINT m_iFrame;                          // original +0x40, the last frame number sent
    LONG m_cRef;                            // original +0x44
    BOOL m_fInFrame;                        // original +0x48, a start of frame was sent and no end yet
};
