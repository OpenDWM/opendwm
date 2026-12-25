// Presenting to an indirect display on 19041-19045 (IndirectPresent.h).

#include "platform/IndirectPresent.h"

#include "platform/Log.h"
#include "platform/Platform.h"

const IID Platform::IID_IDXGISwapChainDWM1 = {0xfc4f7700, 0x8c88, 0x43fb, {0xaa, 0x4f, 0x44, 0xc4, 0xa5, 0x84, 0xdc, 0x19}};

Platform::IDXGISwapChainDWM1 *Platform::QueryIndirectPresenter(IUnknown *pChain, bool fIndirectDisplay)
{
    DWORD build = GetOsBuild();
    if (!fIndirectDisplay || build < c_build19041 || build > c_build19045)
        return nullptr;
    IDXGISwapChainDWM1 *pPresenter = nullptr;
    HRESULT hr = pChain->QueryInterface(IID_IDXGISwapChainDWM1, reinterpret_cast<void **>(&pPresenter));
    PlatformLog::Write(L"indirect: the chain's IDXGISwapChainDWM1 0x%08X", hr);
    return SUCCEEDED(hr) ? pPresenter : nullptr;
}

HRESULT Platform::PresentIndirect(IDXGISwapChainDWM1 *pPresenter, UINT uSyncInterval, UINT uFlags,
                                  const RECT *prgDirty, UINT cDirty)
{
    return pPresenter->lpVtbl->PresentDWM(pPresenter, uSyncInterval, uFlags, cDirty, cDirty ? prgDirty : nullptr, 0,
                                          nullptr, nullptr, 0);
}
