#pragma once

// docs/CReleaseCountedObjectCB.md

#include "CDynamicArray.h"

class CReleaseCountedObjectCB : public CDynamicArrayCallback
{
public:
    BOOL Callback(void *pvElement, ULONG index) override;
};
