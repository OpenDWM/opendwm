#pragma once

// docs/CDisplayManager.md: the owner of the current display set, rebuilt when the display or adapter counters change.

#include "CCriticalSection.h"

class CDisplaySet;
class CDXGIEnumeration;

// What UpdateDisplayState found (names are guesses): 1 a new display set (the targets are released), 2 an invalid one
// or a new enumeration.
namespace DisplayStateComparison
{
    enum Enum
    {
        Same = 0,
        Changed = 1,
        Invalid = 2,
    };
}

class CDisplayManager
{
public:
    CDisplayManager();
    ~CDisplayManager();

    HRESULT Init();

    HRESULT UpdateDisplayState(bool fForce, bool *pfTierChanged, DisplayStateComparison::Enum *pComparison);
    HRESULT GetCurrentDisplaySet(const CDisplaySet **ppDisplaySet);
    void ScheduleUpdate();

    void IncrementUseRef();
    void DecrementUseRef();

private:
    void CheckInUse();
    HRESULT DeriveCurrentDisplaySet(const CDisplaySet **ppDisplaySet, DisplayStateComparison::Enum *pComparison);
    HRESULT CreateNewDisplaySet(const CDXGIEnumeration *pEnumeration, ULONG displayUniqueness, ULONG updateGeneration,
                                ULONG adaptersUniqueness, ULONG reservedGeneration, const CDisplaySet **ppDisplaySet);

public:
    CCriticalSection m_lock;                // +0x00 (flag at +0x28)
    const CDisplaySet *m_pCurrentSet;       // +0x30 a reference
    CDXGIEnumeration *m_pEnumeration;       // +0x38 the device manager makes its devices from it
    HRESULT m_hrLastUpdate;                 // +0x40
    volatile LONG m_cUseRef;                // +0x44 the composition engine's users (EnsurePartitionManager)
    volatile LONG m_updateGeneration;       // +0x48 ScheduleUpdate
    LONG m_reservedGeneration;              // +0x4C nothing changes it
};
static_assert(sizeof(CDisplayManager) == 0x50, "CDisplayManager layout");

extern CDisplayManager g_DisplayManager;       // 0x7FF4E189060
