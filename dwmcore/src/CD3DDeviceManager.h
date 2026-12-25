#pragma once

// docs/CD3DDeviceManager.md: the process's cache of CD3DDeviceLevel1 objects, one per (adapter, key). Render targets
// ask it for the device of their adapter; it is the pool of the devices (their last Release comes back here).

#include "CMILPoolResource.h"
#include "CCriticalSection.h"
#include "DynArray.h"

class CDXGIEnumeration;
class CD3DDeviceLevel1;

class CD3DDeviceManager : public IMILPoolManager
{
public:
    // The adapter and flags of a request (12 bytes).
    struct D3DDeviceCreationParameters
    {
        DWORD dwFlags;              // +0x00 MilRTInitialization flags; 0x10: no window to check
        LUID luidAdapter;           // +0x04
    };

    CD3DDeviceManager();
    ~CD3DDeviceManager();

    static HRESULT Create();
    static void Delete();
    static CD3DDeviceManager *Get();
    static void Release();
    static void NotifyDXGIEnumerationChange();
    // OpenDWM: CD3DDeviceLevel1::TrimMemory of every usable device; true when one returned true.
    static bool TrimMemory();

    HRESULT GetD3DDeviceCreationParams(const GUID &guidKey, HWND hwnd, DWORD dwFlags, LUID luidAdapter,
                                       CD3DDeviceLevel1 **ppDevice);

    // Vtable 0x7FF4E17F870.
    void UnusedNotification(CMILPoolResource *pUnused) override;        // +0x00
    void UnusableNotification(CMILPoolResource *pUnusable) override;    // +0x08

private:
    // One device of the cache (40 bytes).
    struct DeviceRecord
    {
        CD3DDeviceLevel1 *pDevice;                  // +0x00 a reference (the pool's)
        D3DDeviceCreationParameters params;         // +0x08
        GUID guidKey;                               // +0x14
    };

    HRESULT Init();
    void IncCallers();
    void DecCallers();
    void HandleDXGIEnumerationChange();
    HRESULT InitializeD3DReferences(CDXGIEnumeration *pEnumeration);
    HRESULT ComposeCreateParameters(HWND hwnd, DWORD dwFlags, LUID luidAdapter,
                                    D3DDeviceCreationParameters *pParams) const;
    HRESULT GetAvailableDevice(const GUID &guidKey, D3DDeviceCreationParameters *pParams,
                               CD3DDeviceLevel1 **ppDevice) const;
    HRESULT FindDeviceMatch(const GUID &guidKey, D3DDeviceCreationParameters *pParams, UINT uStart, UINT uEnd,
                            CD3DDeviceLevel1 **ppDevice) const;
    HRESULT CreateNewDevice(const GUID &guidKey, D3DDeviceCreationParameters *pParams, CD3DDeviceLevel1 **ppDevice);

    CCriticalSection m_cs;                      // +0x08 (the initialized flag at +0x30)
    UINT m_cCallers;                            // +0x38 Get / Release
    bool m_fD3DReferencesInitialized;           // +0x3C
    CDXGIEnumeration *m_pEnumeration;           // +0x40 AddRef'd
    DynArray<DeviceRecord> m_rgDevices;         // +0x48 the devices, the usable ones first
    UINT m_cUsableDevices;                      // +0x68 the first m_cUsableDevices records can be handed out

    friend struct CD3DDeviceManagerLayout;
};

extern CD3DDeviceManager g_D3DDeviceManager;     // 0x7FF4E189400
