#pragma once

// docs/CDelayLoadedModule.md: a DLL loaded on first use. TInfo supplies the file name (Name) and the OS check
// (CheckOS). The load is attempted once; the outcome is kept in m_hrLoad.

#include "Instrumentation.h"

template <typename TInfo>
class CDelayLoadedModule
{
public:
    // The static initializer of the only instance (0x7FF4E106D34) and its atexit destructor (0x7FF4E174C8C).
    CDelayLoadedModule() : m_hrLoad(WINCODEC_ERR_NOTINITIALIZED), m_hModule(nullptr) {}

    ~CDelayLoadedModule()
    {
        if (m_hModule)
            FreeLibrary(m_hModule);
    }

    HRESULT Load();

    HMODULE GetModule() const { return m_hModule; }

    HRESULT m_hrLoad;           // +0x00 WINCODEC_ERR_NOTINITIALIZED until the first Load
    HMODULE m_hModule;          // +0x08
};

// 0x7FF4E154190 CDelayLoadedModule<DWMAPI::CDWMAPIModuleInfo>::Load
// WINCODEC_ERR_UNSUPPORTEDVERSION when the OS is too old. A second thread that loads the module concurrently gives its
// reference back.
template <typename TInfo>
HRESULT CDelayLoadedModule<TInfo>::Load()
{
    HRESULT hr = m_hrLoad;
    if (hr == WINCODEC_ERR_NOTINITIALIZED)
    {
        bool fSupported = TInfo::CheckOS();
        hr = fSupported ? S_OK : WINCODEC_ERR_UNSUPPORTEDVERSION;
        if (fSupported)
        {
            HMODULE hModule = LoadLibraryW(TInfo::Name);
            if (!hModule)
            {
                hr = HrFromLastError();
                DoStackCapture(hr, 87);
            }
            if (SUCCEEDED(hr)
                && InterlockedCompareExchangePointer((PVOID volatile *)&m_hModule, hModule, nullptr) != nullptr)
                FreeLibrary(hModule);
        }
        m_hrLoad = hr;
    }
    return hr;
}
