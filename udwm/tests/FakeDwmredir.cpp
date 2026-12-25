// Fakes for what uDWM.dll gets from dwmredir.dll and the DLL entry point, for the host tests.

#include "dwmredir.h"

HINSTANCE g_hInstance;

extern "C" {

HRESULT DwmVersionCheck(UINT)
{
    return S_OK;
}

HRESULT DwmRedirectionManagerInitialize(CompositionInfo *, IDwmRedirectionClient *,
                                        HRESULT (*)(const MIL_MESSAGE *), IDwmRedirectionManager **ppManager)
{
    *ppManager = nullptr;
    return S_OK;
}

void DwmRedirectionManagerSetClientChannel(MIL_CHANNEL__ *)
{
}

HRESULT DwmRedirectionManagerSetClientRenderTarget(MIL_CHANNEL__ *, UINT)
{
    return S_OK;
}

HRESULT DwmRedirectionManagerShutdown()
{
    return S_OK;
}

// OpenDWM's own export: no key is handed over here; UserKeys::SetSourceForTests stands in for one.
BOOL DwmRedirectionManagerOpenUserKey(BOOL, HKEY *phKey)
{
    *phKey = nullptr;
    return FALSE;
}

}
