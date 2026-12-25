// PORT10: the user's DWM settings keys. See UserKeys.h.

#include "platform/UserKeys.h"

namespace
{
HKEY s_rghKeys[2];      // preferences, policies
volatile LONG s_lock;   // a spin lock: held for a handle duplication or two closes

void Lock()
{
    while (InterlockedCompareExchange(&s_lock, 1, 0))
        YieldProcessor();
}

void Unlock()
{
    InterlockedExchange(&s_lock, 0);
}
}

extern "C" void DwmRedirectionManagerSetUserKeys(HKEY hkeyPreferences, HKEY hkeyPolicies)
{
    Lock();
    HKEY rghOld[2] = {s_rghKeys[0], s_rghKeys[1]};
    s_rghKeys[0] = hkeyPreferences;
    s_rghKeys[1] = hkeyPolicies;
    Unlock();
    for (HKEY hKey : rghOld)
    {
        if (hKey && hKey != hkeyPreferences && hKey != hkeyPolicies)
            RegCloseKey(hKey);
    }
}

extern "C" BOOL DwmRedirectionManagerOpenUserKey(BOOL fPolicy, HKEY *phKey)
{
    *phKey = nullptr;
    if (!s_rghKeys[fPolicy ? 1 : 0])
        return FALSE;   // (Windows 7, always: nothing else happens there)
    BOOL fResult = FALSE;
    Lock();
    HKEY hKey = s_rghKeys[fPolicy ? 1 : 0];
    if (hKey)
    {
        HANDLE hCopy = nullptr;
        fResult = DuplicateHandle(GetCurrentProcess(), hKey, GetCurrentProcess(), &hCopy, 0, FALSE, DUPLICATE_SAME_ACCESS);
        if (fResult)
            *phKey = static_cast<HKEY>(hCopy);
    }
    Unlock();
    return fResult;
}
