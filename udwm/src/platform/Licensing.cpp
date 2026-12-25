// PORT10: the DWM's product-policy checks on 10240 (docs/win10-plan.md, Phase 3). See Licensing.h.

#include "platform/Licensing.h"

#include <slpublic.h>

#include "platform/Platform.h"

namespace
{
bool SameText(const WCHAR *a, const WCHAR *b)
{
    while (*a && *a == *b)
        ++a, ++b;
    return *a == *b;
}
}

bool Licensing::IsDroppedFeatureAllowed(const WCHAR *pszName)
{
    static const WCHAR *const c_rgpszDropped[] = {
        L"Microsoft-Windows-DesktopWindowManager-Core-CompositionAllowed",
        L"Microsoft-Windows-DesktopWindowManager-Core-ThumbnailsAllowed",
    };
    bool fDropped = false;
    for (const WCHAR *psz : c_rgpszDropped)
        fDropped = fDropped || SameText(psz, pszName);
    if (!fDropped || Platform::IsWin7())
        return false;
    DWORD value = 0;
    return FAILED(SLGetWindowsInformationDWORD(pszName, &value));   // absent from the policy, not set to 0
}
