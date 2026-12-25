#pragma once

// docs/HANDLE_TABLE.md: a growable array of fixed-size handle entries, indexed by handle value. Index 0 is never used;
// an entry is free when its first DWORD (the object type) is 0. Embedded in CMilSlaveHandleTable (16-byte entries) and
// CMilMasterHandleTable (12-byte entries), which define the entry structs.

#include "WPF.h"

class HANDLE_TABLE
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    explicit HANDLE_TABLE(UINT cbEntry);
    virtual ~HANDLE_TABLE();                    // vtable HANDLE_TABLE::`vftable': the deleting destructor only

    BOOL ValidEntry(UINT h) const;
    DWORD GetObjectType(UINT h);
    void DestroyHandle(UINT h);
    HRESULT GetNewEntry(DWORD type, UINT *ph);
    HRESULT AssignEntry(UINT h, DWORD type);
    HRESULT ResizeToFit(UINT n);

    // The entry of handle h (no range check). Its first DWORD is the object type.
    template <typename T>
    T *EntryAt(UINT h) const
    {
        return reinterpret_cast<T *>(m_pbEntries + h * m_cbEntry);
    }

    UINT GetCapacity() const { return m_cEntries; }

    static const UINT c_cMaxEntries = 0x4000000;    // 2^26 handles
    static const UINT c_cGrowth = 1024;

private:
    HRESULT Resize(UINT n);

public:
    UINT m_cbEntry;         // +0x08
    UINT m_cEntries;        // +0x0C capacity: handles 0 .. m_cEntries - 1
    UINT m_iNextFree;       // +0x10 where the next search starts (1 at first)
    BYTE *m_pbEntries;      // +0x18 m_cEntries * m_cbEntry bytes
};
static_assert(offsetof(HANDLE_TABLE, m_cbEntry) == 0x08, "HANDLE_TABLE layout");
static_assert(offsetof(HANDLE_TABLE, m_iNextFree) == 0x10, "HANDLE_TABLE layout");
static_assert(offsetof(HANDLE_TABLE, m_pbEntries) == 0x18, "HANDLE_TABLE layout");
static_assert(sizeof(HANDLE_TABLE) == 0x20, "HANDLE_TABLE layout");
