// docs/CD3DModuleLoader.md

#include "CD3DModuleLoader.h"
#include "CD3DModuleLoaderInternal.h"
#include "Instrumentation.h"
#include "PrivateImports.h"

// 0x7FF4E1072B0 CD3DModuleLoader::Startup
HRESULT CD3DModuleLoader::Startup()
{
    return g_D3DModuleLoader.Init();
}

// 0x7FF4E15496C CD3DModuleLoader::Shutdown
void CD3DModuleLoader::Shutdown()
{
    g_D3DModuleLoader.CleanupD3DReferences();
}

// 0x7FF4E0FF930 CD3DModuleLoader::CreateD3DObjects
HRESULT CD3DModuleLoader::CreateD3DObjects(CDXGIEnumeration **ppEnumeration)
{
    HRESULT hr = g_D3DModuleLoader.CreateD3DObjects(ppEnumeration);
    TranslateDXGIorD3DErrorInContext(hr, (DXGIFunctionContext::Enum)5, &hr);
    return hr;
}

// 0x7FF4E0B1084 CD3DModuleLoader::GetAdaptersUniqueness
// The win32k counter that changes when an adapter is added or removed.
UINT CD3DModuleLoader::GetAdaptersUniqueness()
{
    return DrvQueryAdapterPopulationUniqueness();
}

// 0x7FF4E0B1094 CD3DModuleLoader::GetDisplayUniqueness
// The win32k counter that changes with the display configuration.
UINT CD3DModuleLoader::GetDisplayUniqueness()
{
    return GdiEntry13();
}
