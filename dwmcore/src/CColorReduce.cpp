// docs/CColorReduce.md

#include "CColorReduce.h"

// 0x7FF4E1692B8 CColorReduce::QueryInterface
HRESULT CColorReduce::QueryInterface(REFIID riid, void **ppv)
{
    if (riid != IID_IUnknown)
    {
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    *ppv = this;
    AddRef();
    return S_OK;
}

// 0x7FF4E169304 CColorReduce::AddRef
ULONG CColorReduce::AddRef()
{
    return ++m_cRef;
}

// 0x7FF4E169314 CColorReduce::Release
// Deletes at a count of 1 or less (the count is not decremented first).
ULONG CColorReduce::Release()
{
    if (m_cRef <= 1)
    {
        delete this;
        return 0;
    }
    return --m_cRef;
}

// 0x7FF4E169340 CColorReduce::`vector deleting destructor'
