#pragma once

// PORT10: hosted mode (docs/win10-plan.md, Phase 3, "frames only"). `dwm.exe --hosted` runs the stack as an ordinary
// process on top of the running DWM: it does not register with win32k (the genuine DWM holds the slot), composes into
// a host window instead of the screen (udwm's platform layer sees the same command line), and gets its window stream
// from an observer that watches the real top-level windows and synthesizes the Win7 kernel messages for them. There is
// no window content: only the registered DWM can open redirection surfaces, so client areas stay empty, and the frames,
// glass and blur that uDWM draws from the file theme are what hosted mode shows.
//
// The observer's messages reach the port thread through the port itself, in order with everything else: it sends this
// process a user-mode datagram, id c_idInject, whose payload is a whole Win7 kernel message (id first). The receive shim
// (Imports.cpp) unwraps it into a kernel datagram, for this process's own messages only. Nothing else can make a message
// look like the kernel's.

#include <windows.h>

namespace Hosted
{
const ULONG c_idInject = 0x4F000001;

// "--hosted" on the command line (dwm.exe's and, for udwm, the process's).
bool IsHostedCommandLine(const char *pszCmdLine);
bool IsHosted();

// WinMain, before CDwmAppHost::Initialize: create the host window on its own thread (class OpenDwmHostedDesktop).
HRESULT Start();

// The receive shim, with each message this process receives: remembers the port (the observer sends to it), and
// unwraps an inject datagram of this process in place. Returns true if it was one.
bool OnReceive(HANDLE hPort, BYTE *pMsg);

// The unwrapping alone, in any mode: the receive shim's own inject datagrams (a takeover's translator has the stack
// told of the shown desktop's shell window this way, Translate::ShellWindowStale).
bool Unwrap(BYTE *pMsg);

// DwmStartRedirection / DwmStopRedirection in hosted mode: start the observer (it sends the bring-up, as
// zzzDwmStartRedirection would) and stop it.
void StartObserver();
void StopObserver();

// A line in C:\opendwm\hosted.log in hosted mode, or in <LogDir>\dwm.log in a 10240 takeover when
// HKLM\SOFTWARE\OpenDWM LogDir is set (Phase 4); nothing otherwise. printf-style, ASCII.
void Log(const WCHAR *pszFormat, ...);
}
