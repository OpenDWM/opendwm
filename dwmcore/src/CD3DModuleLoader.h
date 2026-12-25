#pragma once

// docs/CD3DModuleLoader.md: the facade of the Direct3D 10.1 loader. DwmCoreDllMain calls Startup and Shutdown; the
// device manager creates the DXGI enumeration through CreateD3DObjects. The state is the singleton
// CD3DModuleLoaderInternal.

#include "dwmcore.h"

class CDXGIEnumeration;
class CD3DDeviceManager;
class CDisplayManager;
class CDisplaySet;

class CD3DModuleLoader
{
    friend class CD3DDeviceManager;
    friend class CDisplayManager;
    friend class CDisplaySet;

public:
    static HRESULT Startup();
    static void Shutdown();

    static HRESULT CreateD3DObjects(CDXGIEnumeration **ppEnumeration);

private:
    static UINT GetAdaptersUniqueness();
    static UINT GetDisplayUniqueness();
};
