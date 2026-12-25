// docs/CMTALock.md

#include "CMTALock.h"
#include <objidl.h>

// 0x7FF4E0B5E68 CMTALock::CMTALock
CMTALock::CMTALock()
{
    m_lock.m_fInitialized = false;
    if (!IsSTApartment())
        m_lock.Init();
}

// 0x7FF4E0B5E9C CMTALock::IsSTApartment
// FALSE on MTA (APTTYPE 1) and neutral (2) threads; TRUE on STA threads and when the apartment cannot be determined.
BOOL CMTALock::IsSTApartment()
{
    BOOL fSTA = TRUE;
    IComThreadingInfo *pInfo = nullptr;
    if (SUCCEEDED(CoGetObjectContext(IID_IComThreadingInfo, (void **)&pInfo)))
    {
        APTTYPE type;
        if (SUCCEEDED(pInfo->GetCurrentApartmentType(&type)) && (type == APTTYPE_MTA || type == APTTYPE_NA))
            fSTA = FALSE;
        if (pInfo)
            pInfo->Release();
    }
    return fSTA;
}

// 0x7FF4E0B5ED8 CMTALock::~CMTALock
// 0x7FF4E16C478 CMTALock::`vector deleting destructor'
CMTALock::~CMTALock()
{
    m_lock.DeInit();
}

// 0x7FF4E0BBD90 CMTALock::Enter
void CMTALock::Enter()
{
    if (m_lock.m_fInitialized)
        m_lock.Enter();
}

// 0x7FF4E0C0FC8 CMTALock::Leave
void CMTALock::Leave()
{
    if (m_lock.m_fInitialized)
        m_lock.Leave();
}
