#pragma once

// docs/DWMAPI.md: dwmapi.dll, delay-loaded (DwmIsCompositionEnabled, with a stub when the DLL is not available).

#include "CDelayLoadedModule.h"

namespace DWMAPI
{
    struct CDWMAPIModuleInfo
    {
        static const WCHAR Name[];
        static bool CheckOS();
    };

    HRESULT Load();
    FARPROC GetProcAddress(const char *pszName);
    bool CheckOS();

    HRESULT DwmIsCompositionEnabled(BOOL *pfEnabled);
    HRESULT LOAD_DwmIsCompositionEnabled(BOOL *pfEnabled);
    HRESULT STUB_DwmIsCompositionEnabled(BOOL *pfEnabled);

    extern CDelayLoadedModule<CDWMAPIModuleInfo> m_Module;                  // 0x7FF4E1891C0
    extern HRESULT (*m_PFNDwmIsCompositionEnabled)(BOOL *pfEnabled);       // 0x7FF4E195200
}
