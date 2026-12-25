#include "CReleaseCountedObjectCB.h"

#include "CCountedObject.h"

// 0x100010FFC CReleaseCountedObjectCB::Callback
// BUG FIX (dwm.md 10.2): pvElement is the address of the slot. The original releases that address as the object.
BOOL CReleaseCountedObjectCB::Callback(void *pvElement, ULONG)
{
    (*static_cast<CCountedObject **>(pvElement))->Release();
    return TRUE;
}
