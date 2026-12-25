#pragma once

// docs/CCommonRegistryData.md: Direct3D switches read from HKCU\Software\Microsoft\Avalon.Graphics at startup, and the
// blur sigma.

#include "dwmcore.h"

class CCommonRegistryData
{
public:
    static HRESULT InitializeFromRegistry();

    static BOOL UseD3D10DebugLayer() { return m_fUseD3D10DebugLayer; }
    static BOOL Force10Level9() { return m_fForce10Level9; }
    static BOOL Force10OnWDDM1_0() { return m_fForce10OnWDDM1_0; }
    static float BlurSigma() { return m_flBlurSigma; }

private:
    static BOOL m_fUseD3D10DebugLayer;      // 0x7FF4E19531C "UseD3DDebugLayer"
    static BOOL m_fForce10Level9;           // 0x7FF4E195320 "Force10Level9"
    static BOOL m_fForce10OnWDDM1_0;        // 0x7FF4E195324 "Force10OnWDDM1_0"
    static float m_flBlurSigma;             // 0x7FF4E18CE90 3.0 (not read from the registry in SP1)
};
