// docs/CMILObject.md

#include "CMILObject.h"

// 0x7FF4E0B5C30 CMILObject::CMILObject (inline in the header)
// 0x7FF4E0B5C6C CMILObject::~CMILObject (inline in the header)
// 0x7FF4E172510 CMILObject::`vector deleting destructor'

// 0x7FF4E172544 CMILObject::HrFindInterface
// The base exposes no interface besides IUnknown.
HRESULT CMILObject::HrFindInterface(REFIID riid, void **ppv)
{
    UNREFERENCED_PARAMETER(riid);
    if (!ppv)
        return E_INVALIDARG;
    return E_NOINTERFACE;
}
