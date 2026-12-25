#pragma once

// PORT10: the session's display broker on 19041-19045 (../../docs/rdp-plan.md §8.5 I5, §8.8 2026-12-22). There the
// session's DWM hosts it: 19041's uDWM activates DispBrokerDesktop.SessionBrokerInstance (DispBroker.Desktop.dll) and
// calls its Initialize on its event thread, an MTA thread (uDWM CDesktopManager::InitializeComObjects 0x18004CAE0,
// CDisplayBroker::Initialize 0x18004D7D0), and its Uninitialize when that thread ends (CDisplayBroker::Shutdown
// 0x1800875B8). win32k hands display changes to it by its mode (win32kbase DispBrokerGetCurrentMode 0x1C0007454): a
// remote monitor's arrival (Win32kPnpNotify 0x1C0117444) and, in mode 3, every SetDisplayConfig (xxxUserSetDisplayConfig
// 0x1C0068760). Without a broker no one applies them: RdpIdd's monitor arrives and gets no mode. Windows 7 and 10240
// have none.
//
// Ours runs for the whole process, composition on or off, on a thread of its own in the MTA, and only in the session's
// DWM: a hosted DWM runs beside Windows' own, which has its broker.

#include <windows.h>

namespace Platform
{
// Whether this process hosts the display broker: the session's DWM (Takeover::IsTakeover) on 19041-19045.
bool HostsDisplayBroker();

// Starts the broker's thread when HostsDisplayBroker; once. The thread activates and initializes the broker, logs
// the result, and keeps it until StopDisplayBroker.
void StartDisplayBroker();

// Has the thread uninitialize and release the broker, and waits for it, at most c_msStopDisplayBroker. Any thread, any
// number of times; the first call does it.
const DWORD c_msStopDisplayBroker = 3000;
void StopDisplayBroker();
}
