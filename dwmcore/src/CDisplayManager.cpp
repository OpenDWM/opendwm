// docs/CDisplayManager.md

#include "CDisplayManager.h"
#include "CD3DDeviceManager.h"
#include "CD3DDeviceTable.h"
#include "CD3DModuleLoader.h"
#include "CDisplaySet.h"
#include "CDXGIEnumeration.h"
#include "Instrumentation.h"

// 0x7FF4E10B244 sub_7FF4E10B244 (static initializer; destructor 0x7FF4E174C4C deletes the lock)
CDisplayManager g_DisplayManager;

// 0x7FF4E10B270 CDisplayManager::CDisplayManager
CDisplayManager::CDisplayManager()
{
    m_lock.m_fInitialized = false;
    m_pCurrentSet = nullptr;
    m_pEnumeration = nullptr;
    m_hrLastUpdate = S_OK;
    m_cUseRef = 0;
    m_updateGeneration = 0;
    m_reservedGeneration = 0;
}

// 0x7FF4E174C4C sub_7FF4E174C4C (the atexit destructor of g_DisplayManager)
CDisplayManager::~CDisplayManager()
{
    m_lock.DeInit();
}

// 0x7FF4E1060D0 CDisplayManager::Init
HRESULT CDisplayManager::Init()
{
    return m_lock.Init();
}

// 0x7FF4E0B15F0 CDisplayManager::UpdateDisplayState
// Once per frame: rebuilds the set when it is out of date. A failure right after a success reports "invalid", once.
HRESULT CDisplayManager::UpdateDisplayState(bool fForce, bool *pfTierChanged, DisplayStateComparison::Enum *pComparison)
{
    const CDisplaySet *pCurrent = nullptr;
    const CDisplaySet *pNew = nullptr;
    DisplayStateComparison::Enum comparison = DisplayStateComparison::Same;
    DisplayStateComparison::Enum comparisonDerive = DisplayStateComparison::Same;
    *pfTierChanged = false;

    HRESULT hr = g_DisplayManager.GetCurrentDisplaySet(&pCurrent);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 326);
    }
    else
    {
        if (fForce)
            g_DisplayManager.ScheduleUpdate();
        if (!pCurrent->IsUpToDate())
        {
            hr = g_DisplayManager.DeriveCurrentDisplaySet(&pNew, &comparisonDerive);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 348);
                bool fFailedBefore = FAILED(g_DisplayManager.m_hrLastUpdate);
                comparison = comparisonDerive;
                g_DisplayManager.m_hrLastUpdate = hr;
                if (!fFailedBefore)
                    comparison = DisplayStateComparison::Invalid;
            }
            else
            {
                g_DisplayManager.m_hrLastUpdate = hr;
                *pfTierChanged = true;
                g_DisplayManager.m_lock.Enter();
                if (g_DisplayManager.m_pCurrentSet)
                    g_DisplayManager.m_pCurrentSet->Release();
                g_DisplayManager.m_pCurrentSet = pNew;
                if (pNew)
                    pNew->AddRef();
                g_DisplayManager.m_lock.Leave();
                comparison = comparisonDerive;
            }
        }
    }
    *pComparison = comparison;

    if (FAILED(hr) && hr != MILERR_DISPLAYSTATEINVALID && hr != MILERR_NO_HARDWARE_DEVICE && hr != E_OUTOFMEMORY)
        MilUnexpectedError(hr, L"Could not create display set.");
    if (pNew)
        pNew->Release();
    if (pCurrent)
        pCurrent->Release();
    return hr;
}

// 0x7FF4E0B16A0 CDisplayManager::GetCurrentDisplaySet
// A reference on the current set, which is built on first use.
HRESULT CDisplayManager::GetCurrentDisplaySet(const CDisplaySet **ppDisplaySet)
{
    const CDisplaySet *pSet = nullptr;

    g_DisplayManager.m_lock.Enter();
    if (g_DisplayManager.m_pCurrentSet)
    {
        pSet = g_DisplayManager.m_pCurrentSet;
        pSet->AddRef();
        g_DisplayManager.m_lock.Leave();
        *ppDisplaySet = pSet;
        return S_OK;
    }
    g_DisplayManager.m_lock.Leave();

    HRESULT hr = g_DisplayManager.DeriveCurrentDisplaySet(&pSet, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 429);
        if (pSet)
            pSet->Release();
        return hr;
    }

    g_DisplayManager.m_lock.Enter();
    if (g_DisplayManager.m_pCurrentSet)
    {
        if (pSet)
            pSet->Release();
        pSet = g_DisplayManager.m_pCurrentSet;
    }
    else
    {
        g_DisplayManager.m_pCurrentSet = pSet;
    }
    if (pSet)
        pSet->AddRef();
    g_DisplayManager.m_lock.Leave();
    *ppDisplaySet = pSet;
    return hr;
}

// 0x7FF4E0F7618 CDisplayManager::DeriveCurrentDisplaySet
// Up to five attempts, waiting longer each time: the configuration can change while the set is read. An enumeration
// that no longer matches the displays is dropped. A new set that is equivalent to the current one is not used.
HRESULT CDisplayManager::DeriveCurrentDisplaySet(const CDisplaySet **ppDisplaySet,
                                                 DisplayStateComparison::Enum *pComparison)
{
    const CDisplaySet *pNew = nullptr;
    const CDisplaySet *pOld = nullptr;
    bool fEnumerationChanged = false;
    DisplayStateComparison::Enum comparison = DisplayStateComparison::Same;
    HRESULT hr;

    for (int iTry = 0;;)
    {
        DWORD dwWait = 10 * iTry * iTry;
        if (dwWait)
            Sleep(dwWait);

        if (!g_DisplayManager.m_pEnumeration)
        {
            hr = CD3DModuleLoader::CreateD3DObjects(&g_DisplayManager.m_pEnumeration);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 528);
                goto Done;
            }
        }

        {
            ULONG updateGeneration = g_DisplayManager.m_updateGeneration;
            ULONG reservedGeneration = g_DisplayManager.m_reservedGeneration;
            ULONG displayUniqueness = CD3DModuleLoader::GetDisplayUniqueness();
            ULONG adaptersUniqueness = CD3DModuleLoader::GetAdaptersUniqueness();
            hr = g_DisplayManager.CreateNewDisplaySet(g_DisplayManager.m_pEnumeration, displayUniqueness,
                                                      updateGeneration, adaptersUniqueness, reservedGeneration, &pNew);

            if (hr != MILERR_DISPLAYSTATEINVALID && hr != MILERR_DXGI_ENUMERATION_OUT_OF_SYNC &&
                updateGeneration == static_cast<ULONG>(g_DisplayManager.m_updateGeneration) &&
                displayUniqueness == CD3DModuleLoader::GetDisplayUniqueness() &&
                reservedGeneration == static_cast<ULONG>(g_DisplayManager.m_reservedGeneration) &&
                adaptersUniqueness == CD3DModuleLoader::GetAdaptersUniqueness())
            {
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 590);
                    goto Done;
                }

                if (iTry > 0 && fEnumerationChanged && !pComparison)
                    comparison = DisplayStateComparison::Same;

                g_DisplayManager.m_lock.Enter();
                bool fCurrentUpToDate = g_DisplayManager.m_pCurrentSet && g_DisplayManager.m_pCurrentSet->IsUpToDate();
                bool fNewUpToDate = pNew->IsUpToDate();
                if (fCurrentUpToDate || fNewUpToDate)
                {
                    const CDisplaySet *pCurrent = g_DisplayManager.m_pCurrentSet;
                    if (pCurrent && !fCurrentUpToDate && pCurrent->IsEquivalentTo(pNew))
                    {
                        pCurrent->UpdateUniqueness(pNew);
                        pCurrent = g_DisplayManager.m_pCurrentSet;
                        fCurrentUpToDate = true;
                    }
                    if (fCurrentUpToDate)
                    {
                        // The current set stays.
                        if (pNew)
                            pNew->Release();
                        pNew = pCurrent;
                        if (pNew)
                            pNew->AddRef();
                    }
                    else
                    {
                        pOld = pCurrent;
                        g_DisplayManager.m_pCurrentSet = pNew;
                        if (pNew)
                            pNew->AddRef();
                        if (comparison != DisplayStateComparison::Invalid && pCurrent)
                            comparison = DisplayStateComparison::Changed;
                    }
                    g_DisplayManager.m_lock.Leave();
                    goto Done;
                }

                if (pNew)
                {
                    pNew->Release();
                    pNew = nullptr;
                }
                g_DisplayManager.m_lock.Leave();
            }
            else
            {
                if (hr == MILERR_DXGI_ENUMERATION_OUT_OF_SYNC)
                {
                    if (g_DisplayManager.m_pEnumeration)
                    {
                        fEnumerationChanged = true;
                        g_DisplayManager.m_pEnumeration->Release();
                        g_DisplayManager.m_pEnumeration = nullptr;
                    }
                    comparison = DisplayStateComparison::Invalid;
                }
                if (pNew)
                {
                    pNew->Release();
                    pNew = nullptr;
                }
            }
        }

        if (++iTry >= 5)
        {
            hr = MILERR_DISPLAYSTATEINVALID;
            DoStackCapture(hr, 689);
            break;
        }
    }

Done:
    if (pComparison)
        *pComparison = comparison;
    *ppDisplaySet = pNew;
    if (pOld)
        pOld->Release();
    if (fEnumerationChanged)
    {
        CD3DDeviceManager::NotifyDXGIEnumerationChange();
        CD3DDeviceTable::GetD3DDeviceTable()->SynchronizeValidAdapters(g_DisplayManager.m_pEnumeration);
    }
    return hr;
}

// 0x7FF4E0F7844 CDisplayManager::CreateNewDisplaySet
HRESULT CDisplayManager::CreateNewDisplaySet(const CDXGIEnumeration *pEnumeration, ULONG displayUniqueness,
                                             ULONG updateGeneration, ULONG adaptersUniqueness, ULONG reservedGeneration,
                                             const CDisplaySet **ppDisplaySet)
{
    UINT32 cPaths, cModes;
    HRESULT hr = HRESULT_FROM_WIN32(GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &cPaths, &cModes));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 788);
    }
    else
    {
        CDisplaySet *pSet = nullptr;
        void *pv = CDisplaySet::operator new(sizeof(CDisplaySet), cPaths, cModes);
        if (pv)
            pSet = new (pv) CDisplaySet(displayUniqueness, updateGeneration, adaptersUniqueness, reservedGeneration,
                                        cPaths, cModes);
        if (!pSet)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 796);
        }
        else
        {
            hr = pSet->Init(pEnumeration);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 807);
                pSet->Release();
            }
            else
            {
                *ppDisplaySet = pSet;
            }
        }
    }
    TranslateDXGIorD3DErrorInContext(hr, (DXGIFunctionContext::Enum)4, &hr);
    return hr;
}

// 0x7FF4E1001E0 CDisplayManager::IncrementUseRef
void CDisplayManager::IncrementUseRef()
{
    InterlockedIncrement(&m_cUseRef);
}

// 0x7FF4E119CB0 CDisplayManager::DecrementUseRef
void CDisplayManager::DecrementUseRef()
{
    if (InterlockedDecrement(&m_cUseRef) == 0)
        g_DisplayManager.CheckInUse();
}

// 0x7FF4E119CDC CDisplayManager::CheckInUse
// With no composition left and no other reference on the set, the set and the enumeration go.
void CDisplayManager::CheckInUse()
{
    m_lock.Enter();
    if (m_pCurrentSet && m_pCurrentSet->m_cRef == 1 && !m_cUseRef)
    {
        m_pCurrentSet->Release();
        m_pCurrentSet = nullptr;
        if (m_pEnumeration)
        {
            m_pEnumeration->Release();
            m_pEnumeration = nullptr;
        }
    }
    m_lock.Leave();
}

// 0x7FF4E153FDC CDisplayManager::ScheduleUpdate
void CDisplayManager::ScheduleUpdate()
{
    InterlockedIncrement(&m_updateGeneration);
}
