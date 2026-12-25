// PORT10: hosted mode, dwmredir's side (docs/win10-plan.md, Phase 3). See Hosted.h.

#include <windows.h>

#include "platform/Hosted.h"

namespace
{
// "--hosted" as a whole token of the process's command line, quoted or not.
bool IsHostedCommandLine()
{
    const WCHAR *p = GetCommandLineW();
    static const WCHAR c_szToken[] = L"--hosted";
    while (*p)
    {
        while (*p == L' ' || *p == L'\t')
            ++p;
        bool fQuoted = *p == L'"';
        const WCHAR *pStart = fQuoted ? p + 1 : p;
        const WCHAR *pEnd = pStart;
        while (*pEnd && (fQuoted ? *pEnd != L'"' : (*pEnd != L' ' && *pEnd != L'\t')))
            ++pEnd;
        if (pEnd - pStart == 8)
        {
            int i = 0;
            while (i < 8 && pStart[i] == c_szToken[i])
                ++i;
            if (i == 8)
                return true;
        }
        p = *pEnd ? pEnd + 1 : pEnd;
    }
    return false;
}
}

bool Hosted::IsHosted()
{
    static int s_iHosted = -1;
    if (s_iHosted < 0)
        s_iHosted = IsHostedCommandLine() ? 1 : 0;
    return s_iHosted != 0;
}
