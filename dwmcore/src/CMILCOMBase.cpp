// docs/CMILCOMBase.md

#include "CMILCOMBase.h"
#include "Instrumentation.h"

// 0x7FF4E0B5A70 CMILCOMBase::CMILCOMBase (inline in the header)
// 0x7FF4E0B5A90 CMILCOMBase::~CMILCOMBase (inline in the header)
// 0x7FF4E16B728 CMILCOMBase::`scalar deleting destructor'

// 0x7FF4E0B10C8 CMILCOMBase::InternalAddRef
ULONG CMILCOMBase::InternalAddRef()
{
    if (m_cRef < 0)
    {
        AssertW(L"Tried to AddRef an object which has previously been freed (refcount went to 0).", nullptr,
                L"CMILCOMBase::InternalAddRef", L"d:\\w7rtm\\windows\\dwm\\common\\shared\\milcom.cpp", 31);
    }
    return InterlockedIncrement(&m_cRef);
}

// 0x7FF4E0B1100 CMILCOMBase::InternalRelease
// The count goes to -1 before the object is deleted, so a later AddRef asserts.
ULONG CMILCOMBase::InternalRelease()
{
    ULONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        --m_cRef;
        delete this;
    }
    return cRef;
}

// 0x7FF4E0B5750 CMILCOMBase::InternalQueryInterface
// IID_IUnknown answers this object (the CMILCOMBase subobject); any other IID goes to HrFindInterface. The interface
// returned is AddRef'd.
HRESULT CMILCOMBase::InternalQueryInterface(REFIID riid, void **ppv)
{
    HRESULT hr = E_INVALIDARG;
    if (ppv)
    {
        if (riid == IID_IUnknown)
        {
            *ppv = this;
            hr = S_OK;
        }
        else
        {
            hr = HrFindInterface(riid, ppv);
            if (FAILED(hr))
            {
                *ppv = nullptr;
                return hr;
            }
        }
        static_cast<IUnknown *>(*ppv)->AddRef();
    }
    return hr;
}
