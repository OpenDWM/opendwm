// docs/DWMAPI.md

#include "DWMAPI.h"
#include "OSInfo.h"

const WCHAR DWMAPI::CDWMAPIModuleInfo::Name[] = L"DWMAPI.dll";

// 0x7FF4E106D34 sub_7FF4E106D34 (static initializer; destructor 0x7FF4E174C8C)
CDelayLoadedModule<DWMAPI::CDWMAPIModuleInfo> DWMAPI::m_Module;

// The first call resolves the import and replaces the pointer.
HRESULT (*DWMAPI::m_PFNDwmIsCompositionEnabled)(BOOL *) = DWMAPI::LOAD_DwmIsCompositionEnabled;

bool DWMAPI::CDWMAPIModuleInfo::CheckOS()
{
    return DWMAPI::CheckOS();
}

// 0x7FF4E1540D0 DWMAPI::Load
HRESULT DWMAPI::Load()
{
    return m_Module.Load();
}

// 0x7FF4E1540E4 DWMAPI::GetProcAddress
// The binary always looks up "DwmGetTransportAttributes" (its only caller's name).
FARPROC DWMAPI::GetProcAddress(const char *pszName)
{
    return ::GetProcAddress(m_Module.GetModule(), pszName);
}

// 0x7FF4E154100 DWMAPI::CheckOS
// Vista and later.
bool DWMAPI::CheckOS()
{
    return OSInfo::MajorVersion >= 6;
}

// 0x7FF4E154114 DWMAPI::LOAD_DwmIsCompositionEnabled
HRESULT DWMAPI::LOAD_DwmIsCompositionEnabled(BOOL *pfEnabled)
{
    HRESULT (WINAPI *pfn)(BOOL *) = nullptr;
    if (SUCCEEDED(m_Module.Load()))
        pfn = (HRESULT (WINAPI *)(BOOL *))::GetProcAddress(m_Module.GetModule(), "DwmIsCompositionEnabled");
    if (!pfn)
        pfn = STUB_DwmIsCompositionEnabled;
    m_PFNDwmIsCompositionEnabled = pfn;
    return pfn(pfEnabled);
}

// 0x7FF4E154174 DWMAPI::DwmIsCompositionEnabled
HRESULT DWMAPI::DwmIsCompositionEnabled(BOOL *pfEnabled)
{
    return m_PFNDwmIsCompositionEnabled(pfEnabled);
}

// 0x7FF4E154184 DWMAPI::STUB_DwmIsCompositionEnabled
// Without dwmapi.dll composition is reported as disabled.
HRESULT DWMAPI::STUB_DwmIsCompositionEnabled(BOOL *pfEnabled)
{
    *pfEnabled = FALSE;
    return S_OK;
}
