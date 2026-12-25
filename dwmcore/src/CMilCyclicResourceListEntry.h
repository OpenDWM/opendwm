#pragma once

// docs/CMilCyclicResourceListEntry.md: a secondary base of the group resources that can form reference cycles
// (geometry and transform groups, combined geometries). Each registers in its handle table's list, which breaks the
// cycles when the table goes (CMilSlaveHandleTable::BreakLinksForCyclicResources).

#include "dwmcore.h"

class CMilSlaveHandleTable;
class CMilSlaveResource;

class CMilCyclicResourceListEntry
{
public:
    // The resource this entry belongs to (the only slot; the base vtable is a folded pure one).
    virtual CMilSlaveResource *GetResource() = 0;

    LIST_ENTRY m_link;      // +0x08 in the table's list; self-linked once unlinked

protected:
    explicit CMilCyclicResourceListEntry(CMilSlaveHandleTable *pTable);
    ~CMilCyclicResourceListEntry();
};
static_assert(offsetof(CMilCyclicResourceListEntry, m_link) == 0x08, "CMilCyclicResourceListEntry layout");
static_assert(sizeof(CMilCyclicResourceListEntry) == 0x18, "CMilCyclicResourceListEntry layout");
