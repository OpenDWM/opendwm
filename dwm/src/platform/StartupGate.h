#pragma once

// PORT10: the first composition decision comes before input idle (docs/win10-plan.md section 6, 2026-11-27, "RDP").
//
// From Windows 8 on, winlogon starts the DWM (10240 dwminit DwmpCreateSessionProcessWorker 0x1800028C0) and waits for
// it to be input-idle before it goes on to LogonUI. 10240's dwm.exe composes before its message loop
// (CDwmAppHost::Run 0x140002200: StartComposition, LpcSyncFlush, then GetMessageW), so nothing in a new session runs
// before composition does. Windows 7's dwm.exe, started by uxsms, enters its loop first and composes from the port thread
// (Run's OnThemeChanged -> 0x40000039 -> ProcessModeChange): on Windows 10, LogonUI then ran in a session that was not
// composed yet. Here, Run waits for the first ProcessModeChange to finish, whatever it decided.
//
// Windows 7: nothing waits.

namespace StartupGate
{
// The end of a ProcessModeChange: composition runs, or will not. The first one opens the gate; later ones change nothing.
void ModeDecided();

// Before the message loop: on Windows 10, until the first ModeDecided, at most c_msMaxWait (StartupGate.cpp).
void WaitForFirstModeDecision();

// Tests: closes the gate again.
void ResetForTests();
}
