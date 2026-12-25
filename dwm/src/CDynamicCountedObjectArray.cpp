#include "CDynamicCountedObjectArray.h"

#include "CReleaseCountedObjectCB.h"

// 0x100003DE0 CDynamicCountedObjectArray::CDynamicCountedObjectArray
CDynamicCountedObjectArray::CDynamicCountedObjectArray() : CDynamicArray(sizeof(CCountedObject *))
{
}

// 0x10000803C CDynamicCountedObjectArray::~CDynamicCountedObjectArray
CDynamicCountedObjectArray::~CDynamicCountedObjectArray()
{
    if (m_pbData)
    {
        CReleaseCountedObjectCB callback;
        Iterate(&callback);
    }
}

// 0x10000A26C CDynamicCountedObjectArray::Add
BOOL CDynamicCountedObjectArray::Add(CCountedObject *pObject)
{
    pObject->AddRef();
    BOOL fAdded = CDynamicArray::Add(&pObject);
    if (!fAdded)
        pObject->Release();
    return fAdded;
}

// 0x100008340 CDynamicCountedObjectArray::Get
// Takes no reference.
CCountedObject *CDynamicCountedObjectArray::Get(ULONG index)
{
    CCountedObject *pObject;
    return CDynamicArray::Get(&pObject, index) ? pObject : nullptr;
}

// 0x10000828C CDynamicCountedObjectArray::Remove
BOOL CDynamicCountedObjectArray::Remove(ULONG index)
{
    if (!m_pbData || index >= m_cCount)
        return FALSE;

    reinterpret_cast<CCountedObject **>(m_pbData)[index]->Release();
    return CDynamicArray::Remove(index);
}
