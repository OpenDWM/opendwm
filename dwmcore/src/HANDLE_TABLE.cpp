// docs/HANDLE_TABLE.md

#include "HANDLE_TABLE.h"
#include "Instrumentation.h"

// 0x7FF4E0FEEE0 HANDLE_TABLE::HANDLE_TABLE
HANDLE_TABLE::HANDLE_TABLE(UINT cbEntry)
    : m_cbEntry(cbEntry), m_cEntries(0), m_iNextFree(1), m_pbEntries(nullptr)
{
}

// 0x7FF4E118788 HANDLE_TABLE::~HANDLE_TABLE
// The owner has released what the entries refer to.
HANDLE_TABLE::~HANDLE_TABLE()
{
    GpFree(m_pbEntries);
}

// 0x7FF4E0D9C70 HANDLE_TABLE::ValidEntry
BOOL HANDLE_TABLE::ValidEntry(UINT h) const
{
    return h != 0 && h < m_cEntries && *EntryAt<DWORD>(h) != 0;
}

// 0x7FF4E0DAE30 HANDLE_TABLE::GetObjectType
DWORD HANDLE_TABLE::GetObjectType(UINT h)
{
    if (h != 0 && h < m_cEntries)
        return *EntryAt<DWORD>(h);
    return 0;
}

// 0x7FF4E0DB8B8 HANDLE_TABLE::DestroyHandle
// No range check: the callers pass valid handles.
void HANDLE_TABLE::DestroyHandle(UINT h)
{
    memset(m_pbEntries + h * m_cbEntry, 0, m_cbEntry);
}

// 0x7FF4E0DC1A0 HANDLE_TABLE::GetNewEntry
// Finds a free entry, searching from the hint and wrapping around (0 is skipped); grows the table by 1024 entries when
// every entry is used. The entry gets `type`.
HRESULT HANDLE_TABLE::GetNewEntry(DWORD type, UINT *ph)
{
    HRESULT hr = S_OK;

    if (m_cEntries < c_cGrowth)
    {
        hr = Resize(c_cGrowth);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 288);
            return hr;
        }
    }

    *ph = 0;
    UINT h = m_iNextFree;
    while (*EntryAt<DWORD>(h) != 0)
    {
        if (++h == m_cEntries)
            h = 1;
        if (h == m_iNextFree)
        {
            h = 0;
            break;
        }
    }

    UINT cEntries = m_cEntries;
    m_iNextFree = h + 1;
    if (h + 1 == cEntries)
        m_iNextFree = 1;

    if (h == 0)
    {
        // Full: the first new entry is the old capacity.
        h = cEntries;
        hr = ResizeToFit(cEntries);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 342);
            return hr;
        }
        m_iNextFree = h + 1;
    }

    *ph = h;
    *EntryAt<DWORD>(h) = type;
    return hr;
}

// 0x7FF4E0DC2B8 HANDLE_TABLE::AssignEntry
// Takes the entry of a handle the caller chose; grows the table to reach it. E_INVALIDARG when the entry is used.
HRESULT HANDLE_TABLE::AssignEntry(UINT h, DWORD type)
{
    HRESULT hr = S_OK;

    if (type == 0 || h == 0)
        IFCFAIL(E_INVALIDARG, 400);

    if (h >= m_cEntries)
        IFC(ResizeToFit(h), 413);

    if (*EntryAt<DWORD>(h) != 0)
        IFCFAIL(E_INVALIDARG, 428);

    *EntryAt<DWORD>(h) = type;

Cleanup:
    return hr;
}

// 0x7FF4E0FA638 HANDLE_TABLE::ResizeToFit
// Makes handle n addressable, with 1024 entries to spare (at most 2^26 entries).
HRESULT HANDLE_TABLE::ResizeToFit(UINT n)
{
    HRESULT hr = S_OK;

    if (n >= c_cMaxEntries)
        IFCFAIL(UCEERR_OUTOFHANDLES, 141);

    {
        UINT cNew = n + c_cGrowth;
        if (cNew < n)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 157);
        if (cNew > c_cMaxEntries)
            cNew = c_cMaxEntries;

        if (cNew > m_cEntries)
            IFC(Resize(cNew), 177);
    }

Cleanup:
    return hr;
}

// 0x7FF4E0FA694 HANDLE_TABLE::Resize
// Grows (never shrinks) the array to n entries; the new entries are zero.
HRESULT HANDLE_TABLE::Resize(UINT n)
{
    HRESULT hr = S_OK;

    if (n < m_cEntries)
        IFCFAIL(E_INVALIDARG, 221);

    {
        unsigned __int64 cbOld = static_cast<unsigned __int64>(m_cbEntry) * m_cEntries;
        if (cbOld > 0xFFFFFFFF)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 224);
        unsigned __int64 cbNew = static_cast<unsigned __int64>(m_cbEntry) * n;
        if (cbNew > 0xFFFFFFFF)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 225);

        BYTE *pb = static_cast<BYTE *>(ReallocHeap(m_pbEntries, static_cast<UINT>(cbNew)));
        if (!pb)
            IFCFAIL(E_OUTOFMEMORY, 229);

        memset(pb + static_cast<UINT>(cbOld), 0, static_cast<UINT>(cbNew) - static_cast<UINT>(cbOld));
        m_pbEntries = pb;
        m_cEntries = n;
    }

Cleanup:
    return hr;
}
