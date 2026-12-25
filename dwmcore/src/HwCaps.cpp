// docs/HwCaps.md

#include "HwCaps.h"

// 0x7FF4E0F8BE0 HwCaps::CheckDeviceLevel1
HRESULT HwCaps::CheckDeviceLevel1(const CDirect3DCaps &caps)
{
    if ((caps.m_fCap40 && !caps.m_fCap44) || caps.m_fCap48 || caps.m_cMaxTextureStages < 2 ||
        caps.m_cMaxSimultaneousTextures < 2)
    {
        return E_FAIL;
    }
    return S_OK;
}
