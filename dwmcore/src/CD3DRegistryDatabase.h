#pragma once

// docs/CD3DRegistryDatabase.md: the per-adapter error counts of the D3D layer (static). An adapter with 5 unexpected
// errors is disabled for the rest of the process. Despite the names nothing here reads the registry.

#include "DynArray.h"

class CDXGIEnumeration;

struct AdapterErrorCount
{
    LUID luid;                  // +0x00
    UINT cErrors;               // +0x08
};
static_assert(sizeof(AdapterErrorCount) == 12, "AdapterErrorCount layout");

class CD3DRegistryDatabase
{
public:
    static HRESULT InitializeFromRegistry(const CDXGIEnumeration *pEnumeration);
    static void Cleanup();
    static bool ShouldSkipDriverCheck();
    static HRESULT IsAdapterEnabled(LUID luid, bool *pfEnabled);
    static HRESULT DisableAdapter(LUID luid);
    static HRESULT HandleAdapterUnexpectedError(LUID luid);

private:
    static HRESULT InitializeDriversFromRegistry(const CDXGIEnumeration *pEnumeration);
    static bool FindAdapter(LUID luid, UINT *pIndex);

    static DynArray<AdapterErrorCount> m_rgAdapterErrorCounts;  // 0x7FF4E189208
    static bool m_fInitialized;                                 // 0x7FF4E1890B0
    static bool m_fSkipDriverCheck;                             // 0x7FF4E18F9B0 false; nothing writes it
};

// The error count at which an adapter is disabled.
const UINT c_cMaxAdapterErrors = 5;
