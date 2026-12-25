#pragma once

// docs/CDeviceDependentResource.md: a link from an object that holds device resources to the desktop render target,
// which calls ReleaseDeviceResources on the registered objects when the device goes. A base of the cached visual image
// and the GDI sprite bitmap.

#include "WPF.h"

class CComposition;
class CSlaveHWndRenderTarget;
struct IRenderTargetInternal;

class CDeviceDependentResource
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    // Vtable 0x7FF4E17E848.
    virtual void ReleaseDeviceResources();                      // +0x00
    virtual ~CDeviceDependentResource() {}                      // +0x08

    HRESULT GetRenderInterface(bool fFlag, IRenderTargetInternal **ppRenderTarget);

protected:
    explicit CDeviceDependentResource(CComposition *pComposition) : m_pComposition(pComposition), m_pRenderTarget(nullptr) {}

    HRESULT RegisterDeviceDependentResource();

private:
    void UnRegisterDeviceDependentResource();

public:
    CComposition *m_pComposition;               // +0x08
    CSlaveHWndRenderTarget *m_pRenderTarget;    // +0x10 the desktop target while registered
};
static_assert(sizeof(CDeviceDependentResource) == 0x18, "CDeviceDependentResource layout");
