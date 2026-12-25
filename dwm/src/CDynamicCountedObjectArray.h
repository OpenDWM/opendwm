#pragma once

// docs/CDynamicCountedObjectArray.md: a CDynamicArray of CCountedObject pointers, holding a reference to each.

#include "CCountedObject.h"
#include "CDynamicArray.h"

class CDynamicCountedObjectArray : public CDynamicArray
{
public:
    CDynamicCountedObjectArray();
    ~CDynamicCountedObjectArray() override;

    BOOL Add(CCountedObject *pObject);
    CCountedObject *Get(ULONG index);

    // Remove(const void *) stays CDynamicArray's, and takes no reference away.
    using CDynamicArray::Remove;
    BOOL Remove(ULONG index) override;

private:
    using CDynamicArray::Add;
    using CDynamicArray::Get;
};
static_assert(sizeof(CDynamicCountedObjectArray) == sizeof(CDynamicArray), "CDynamicCountedObjectArray layout");
