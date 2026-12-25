#pragma once

// docs/CD3DModuleLoaderInternal.md: the process singleton that loads d3d10_1.dll on first use and creates the DXGI
// enumeration under a lock.

#include "CCriticalSection.h"

class CDXGIEnumeration;

class CD3DModuleLoaderInternal
{
public:
    CD3DModuleLoaderInternal();
    ~CD3DModuleLoaderInternal();

    HRESULT Init();
    HRESULT CreateD3DObjects(CDXGIEnumeration **ppEnumeration);
    void CleanupD3DReferences();

private:
    HRESULT LoadD3DModule();

public:
    CCriticalSection m_cs;      // +0x00 (0x7FF4E189240; the initialized flag is 0x7FF4E189268)
    HRESULT m_hrLoad;           // +0x30 (0x7FF4E189270) the result of the load; c_hrNotLoaded until the first load
};
static_assert(offsetof(CD3DModuleLoaderInternal, m_hrLoad) == 0x30, "CD3DModuleLoaderInternal layout");

extern CD3DModuleLoaderInternal g_D3DModuleLoader;     // 0x7FF4E189240
