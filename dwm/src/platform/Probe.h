#pragma once

// PORT10: dwm.exe --probe (Probe.cpp).

namespace Platform
{
// Whether WinMain's command line asks for the probe ("--probe" [report file]).
bool IsProbeCommandLine(const char *pszCmdLine);

// Runs the probe and returns the process exit code (0: everything this OS needs is there).
int RunProbe(const char *pszCmdLine);
}
