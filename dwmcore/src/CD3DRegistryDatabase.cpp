// docs/CD3DRegistryDatabase.md

#include "CD3DRegistryDatabase.h"
#include "CDXGIEnumeration.h"
#include "CDXGIAdapterLimited.h"
#include "Instrumentation.h"

DynArray<AdapterErrorCount> CD3DRegistryDatabase::m_rgAdapterErrorCounts;
bool CD3DRegistryDatabase::m_fInitialized;
bool CD3DRegistryDatabase::m_fSkipDriverCheck;

// 0x7FF4E102840 CD3DRegistryDatabase::InitializeFromRegistry
HRESULT CD3DRegistryDatabase::InitializeFromRegistry(const CDXGIEnumeration *pEnumeration)
{
    HRESULT hr = InitializeDriversFromRegistry(pEnumeration);
    if (FAILED(hr))
        DoStackCapture(hr, 210);
    m_fInitialized = SUCCEEDED(hr);
    return hr;
}

// 0x7FF4E10286C CD3DRegistryDatabase::InitializeDriversFromRegistry
// Appends an entry with no errors for each adapter (after the entries already there; Cleanup only resets the count).
// On failure the table is emptied.
HRESULT CD3DRegistryDatabase::InitializeDriversFromRegistry(const CDXGIEnumeration *pEnumeration)
{
    HRESULT hr = S_OK;
    if (pEnumeration->GetAdapterCount() == 0)
        return hr;

    for (UINT i = 0; i < pEnumeration->GetAdapterCount(); i++)
    {
        AdapterErrorCount entry;
        entry.luid = pEnumeration->GetAdapterNoRef(i)->GetLuid();
        entry.cErrors = 0;
        hr = m_rgAdapterErrorCounts.Add(entry);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 242);
            break;
        }
    }

    if (FAILED(hr))
        m_rgAdapterErrorCounts.SetCount(0);
    return hr;
}

// 0x7FF4E104270 CD3DRegistryDatabase::ShouldSkipDriverCheck
bool CD3DRegistryDatabase::ShouldSkipDriverCheck()
{
    return m_fSkipDriverCheck;
}

// 0x7FF4E11930C CD3DRegistryDatabase::Cleanup
void CD3DRegistryDatabase::Cleanup()
{
    m_rgAdapterErrorCounts.SetCount(0);
    m_fInitialized = false;
}

// 0x7FF4E156850 CD3DRegistryDatabase::IsAdapterEnabled
HRESULT CD3DRegistryDatabase::IsAdapterEnabled(LUID luid, bool *pfEnabled)
{
    UINT index = 0;
    *pfEnabled = false;
    if (!FindAdapter(luid, &index))
    {
        DoStackCapture(E_INVALIDARG, 69);
        return E_INVALIDARG;
    }
    *pfEnabled = m_rgAdapterErrorCounts[index].cErrors < c_cMaxAdapterErrors;
    return S_OK;
}

// 0x7FF4E1568AC CD3DRegistryDatabase::DisableAdapter
HRESULT CD3DRegistryDatabase::DisableAdapter(LUID luid)
{
    UINT index = 0;
    if (!FindAdapter(luid, &index))
    {
        DoStackCapture(E_INVALIDARG, 106);
        return E_INVALIDARG;
    }
    m_rgAdapterErrorCounts[index].cErrors = c_cMaxAdapterErrors;
    return S_OK;
}

// 0x7FF4E156900 CD3DRegistryDatabase::HandleAdapterUnexpectedError
HRESULT CD3DRegistryDatabase::HandleAdapterUnexpectedError(LUID luid)
{
    UINT index = 0;
    if (!FindAdapter(luid, &index))
    {
        DoStackCapture(E_INVALIDARG, 152);
        return E_INVALIDARG;
    }
    if (m_rgAdapterErrorCounts[index].cErrors < c_cMaxAdapterErrors)
        m_rgAdapterErrorCounts[index].cErrors++;
    return S_OK;
}

// 0x7FF4E156958 CD3DRegistryDatabase::FindAdapter
bool CD3DRegistryDatabase::FindAdapter(LUID luid, UINT *pIndex)
{
    for (UINT i = 0; i < m_rgAdapterErrorCounts.GetCount(); i++)
    {
        const LUID &entry = m_rgAdapterErrorCounts[i].luid;
        if (entry.LowPart == luid.LowPart && entry.HighPart == luid.HighPart)
        {
            *pIndex = i;
            return true;
        }
    }
    return false;
}
