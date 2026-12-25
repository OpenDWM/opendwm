#pragma once

// docs/CWmiInstance.md: one WMI data block of one instance, opened by GUID and read as a WNODE_SINGLE_INSTANCE.

#include <windows.h>
#include <stddef.h>

// The strsafe length loop, which the original has inlined. False when there is no terminator in cchMax.
inline bool StringLengthWithin(const WCHAR *psz, SIZE_T cchMax, SIZE_T *pcch)
{
    SIZE_T cchRemaining = cchMax;
    while (cchRemaining && *psz)
    {
        ++psz;
        --cchRemaining;
    }
    *pcch = cchMax - cchRemaining;
    return cchRemaining != 0;
}

class CWmiInstance
{
public:
    CWmiInstance();
    ~CWmiInstance();

    HRESULT Open(const WCHAR *pszInstanceName, const GUID &guid);
    void Close();

    template <typename T>
    HRESULT Get(T **ppData) { return GetCore(reinterpret_cast<void **>(ppData), sizeof(T)); }

    // Private in the original. Public for the tests: access is part of an MSVC name.
    HRESULT GetCore(void **ppData, SIZE_T cbData);

    HANDLE m_hBlock;                // +0x00 INVALID_HANDLE_VALUE when closed
    DWORD m_cbBuffer;               // +0x08
    BYTE *m_pbBuffer;               // +0x10 from operator new[], as in the original
    DWORD m_dwVersion;              // +0x18 WNODE_HEADER.Version of the last read
    WCHAR m_szInstanceName[200];    // +0x1C
};
static_assert(offsetof(CWmiInstance, m_szInstanceName) == 0x1C, "CWmiInstance layout");
static_assert(sizeof(CWmiInstance) == 0x1B0, "CWmiInstance layout");
