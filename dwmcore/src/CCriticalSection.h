#pragma once

// docs/CCriticalSection.md: a CRITICAL_SECTION followed by an "initialized" byte. Owners call DeleteCriticalSection
// only when Init succeeded (the flag), then clear it.

#include "dwmcore.h"

class CCriticalSection
{
public:
    HRESULT Init();

    void Enter() { EnterCriticalSection(&m_cs); }
    void Leave() { LeaveCriticalSection(&m_cs); }

    // The owners' destructor pattern (inlined everywhere in the binary).
    void DeInit()
    {
        if (m_fInitialized)
        {
            DeleteCriticalSection(&m_cs);
            m_fInitialized = false;
        }
    }

    bool IsInitialized() const { return m_fInitialized; }

    CRITICAL_SECTION m_cs;      // +0x00
    bool m_fInitialized;        // +0x28 set by Init on success
};
static_assert(offsetof(CCriticalSection, m_fInitialized) == 0x28, "CCriticalSection layout");
static_assert(sizeof(CCriticalSection) == 0x30, "CCriticalSection layout");

// Locks the section for the lifetime of the object.
class CCriticalSectionLock
{
public:
    explicit CCriticalSectionLock(CCriticalSection *pcs) : m_pcs(pcs) { m_pcs->Enter(); }
    ~CCriticalSectionLock() { m_pcs->Leave(); }

private:
    CCriticalSection *m_pcs;
};
