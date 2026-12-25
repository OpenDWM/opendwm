// PORT10: indirect displays (../../docs/rdp-plan.md §8.7 step 2). A display whose kernel adapter is an indirect display
// adapter (an IddCx driver's: the WDDM remote display RdpIdd, USB and virtual monitors) is rendered by the adapter of its
// DXGI output, and composes; Windows 7 never asks. The kernel's adapter type query is faked, so this machine's displays
// answer what a test says. Their names open their own adapters, so no test here makes a real LUID mismatch: the VM's
// IDD session does.

#include "Test.h"
#include "CDWMSwapChain.h"
#include "CDXGIAdapterLimited.h"
#include "CDXGIEnumeration.h"
#include "CDisplay.h"
#include "CDisplayManager.h"
#include "CDisplaySet.h"
#include "CRenderTargetManager.h"
#include "FakeWin7Imports.h"
#include "DeviceTestCommon.h"
#include "RemoteOutput.h"
#include "platform/Adapters.h"
#include "platform/IndirectPresent.h"
#include "platform/Platform.h"

#include <stdio.h>
#include <string.h>
#include <winternl.h>
#include <d3dkmthk.h>

namespace
{
// The adapter types of the 19041 VM's IDD session (rdp-plan.md §8.2): RdpIdd's (display, indirect display, ACG) and
// VMware's (render, display, post device, ACG).
const UINT c_typeRdpIdd = 0x142;
const UINT c_typeVMware = 0x10B;
const LONG c_statusInvalidParameter = (LONG)0xC000000D;
const LONG c_statusNotFound = (LONG)0xC0000225;

volatile LONG s_cQueries;
UINT s_type;
LONG s_status;

LONG FakeQuery(UINT hAdapter, UINT *pType)
{
    UNREFERENCED_PARAMETER(hAdapter);
    InterlockedIncrement(&s_cQueries);
    *pType = s_type;
    return s_status;
}

// Every adapter answers the type query with type (and status) on build, until the scope ends.
struct FakeAdapterType
{
    FakeAdapterType(DWORD build, UINT type, LONG status = 0)
    {
        Platform::SetOsBuildForTests(build);
        s_cQueries = 0;
        s_type = type;
        s_status = status;
        Platform::SetAdapterTypeQueryForTests(FakeQuery);
    }
    ~FakeAdapterType()
    {
        Platform::SetAdapterTypeQueryForTests(nullptr);
        BindPlatformFakes();
    }
};

// A display set made now, from a new DXGI enumeration; the display manager's own set and enumeration come back after.
struct FreshDisplaySet
{
    const CDisplaySet *pSavedSet;
    CDXGIEnumeration *pSavedEnumeration;
    const CDisplaySet *pSet = nullptr;
    HRESULT hr;

    FreshDisplaySet()
    {
        g_DisplayManager.m_lock.Enter();
        pSavedSet = g_DisplayManager.m_pCurrentSet;
        pSavedEnumeration = g_DisplayManager.m_pEnumeration;
        g_DisplayManager.m_pCurrentSet = nullptr;
        g_DisplayManager.m_pEnumeration = nullptr;
        g_DisplayManager.m_lock.Leave();
        hr = g_DisplayManager.GetCurrentDisplaySet(&pSet);
    }
    ~FreshDisplaySet()
    {
        if (pSet)
            pSet->Release();
        g_DisplayManager.m_lock.Enter();
        if (g_DisplayManager.m_pCurrentSet)
            g_DisplayManager.m_pCurrentSet->Release();
        if (g_DisplayManager.m_pEnumeration)
            g_DisplayManager.m_pEnumeration->Release();
        g_DisplayManager.m_pCurrentSet = pSavedSet;
        g_DisplayManager.m_pEnumeration = pSavedEnumeration;
        g_DisplayManager.m_lock.Leave();
    }
};

bool SameLuid(const LUID &a, const LUID &b)
{
    return a.LowPart == b.LowPart && a.HighPart == b.HighPart;
}

// The first display attached to the desktop, or false.
bool FirstAttachedDisplay(DISPLAY_DEVICEW *pDevice)
{
    for (DWORD i = 0;; ++i)
    {
        memset(pDevice, 0, sizeof(*pDevice));
        pDevice->cb = sizeof(*pDevice);
        if (!EnumDisplayDevicesW(nullptr, i, pDevice, 0))
            return false;
        if ((pDevice->StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) &&
            !(pDevice->StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER))
            return true;
    }
}

void CloseAdapter(UINT hAdapter)
{
    D3DKMT_CLOSEADAPTER close = {};
    close.hAdapter = hAdapter;
    D3DKMTCloseAdapter(&close);
}
}

// The indirect display bit (6) decides, from 10240 on; a failed query says no. Windows 7 is never asked.
TEST(Indirect_AdapterTypeQuery)
{
    {
        FakeAdapterType fake(Platform::c_build19041, c_typeRdpIdd);
        CHECK(Platform::IsIndirectDisplayAdapter(1));
        CHECK_EQ(s_cQueries, 1);
    }
    {
        FakeAdapterType fake(Platform::c_build19045, c_typeVMware);
        CHECK(!Platform::IsIndirectDisplayAdapter(1));
    }
    {
        FakeAdapterType fake(Platform::c_build10240, c_typeRdpIdd, c_statusInvalidParameter);
        CHECK(!Platform::IsIndirectDisplayAdapter(1));
        CHECK_EQ(s_cQueries, 1);
    }
    {
        FakeAdapterType fake(Platform::c_buildWin7Rtm, c_typeRdpIdd);
        CHECK(!Platform::IsIndirectDisplayAdapter(1));
        CHECK_EQ(s_cQueries, 0);
    }
    {
        FakeAdapterType fake(Platform::c_buildWin7Sp1, c_typeRdpIdd);
        CHECK(!Platform::IsIndirectDisplayAdapter(1));
        CHECK_EQ(s_cQueries, 0);
    }
}

// Every display indirect: each is rendered by its output's adapter, with that adapter's driver version, its mode comes
// from its own adapter's source, and the set composes (no remote display, WDDM caps).
TEST(Indirect_DisplaySetComposesOnRenderAdapter)
{
    FakeAdapterType fake(Platform::c_build19041, c_typeRdpIdd);
    FreshDisplaySet fresh;
    CHECK_EQ(fresh.hr, S_OK);
    const CDisplaySet *pSet = fresh.pSet;
    const CDXGIEnumeration *pEnumeration = g_DisplayManager.m_pEnumeration;
    if (!pSet || !pEnumeration)
        return;
    CHECK(pSet->GetDisplayCount() > 0);
    CHECK(s_cQueries > 0);
    CHECK(!pSet->HasRemoteOrMirrorDisplay());
    CHECK(!pSet->HasNonWddmDisplay());
    MilGraphicsAccelerationCaps caps;
    pSet->GetGraphicsAccelerationCaps(true, nullptr, &caps);
    CHECK_EQ(caps.fHasWDDMSupport, 1u);
    CHECK(caps.TierValue != 0);
    CHECK_EQ(caps.BitsPerPixel, 32u);

    for (UINT i = 0; i < pSet->GetDisplayCount(); ++i)
    {
        const CDisplay *pDisplay = pSet->Display(i);
        printf("    %ls: indirect %d, adapter %08X:%08X, driver %u, %ux%u\n", pDisplay->GetDeviceName(),
               pDisplay->IsIndirect(), (UINT)pDisplay->GetLuid().HighPart, pDisplay->GetLuid().LowPart,
               pDisplay->m_driverVersion, pDisplay->GetMode().Width, pDisplay->GetMode().Height);
        CHECK(pDisplay->IsIndirect());
        CHECK(!pDisplay->IsRemoteOutput());
        CHECK(pDisplay->GetMode().Width > 0 && pDisplay->GetMode().Height > 0);
        CDXGIAdapterLimited *pAdapter = nullptr;
        CHECK_EQ(pEnumeration->GetAdapterNoRefFromLuid(pDisplay->GetLuid(), &pAdapter), S_OK);
        if (!pAdapter)
            continue;
        bool fOutput = false;
        for (UINT j = 0; j < pAdapter->GetOutputCount(); ++j)
            fOutput = fOutput || pAdapter->GetOutputDesc(j).Monitor == pDisplay->GetMonitor();
        CHECK(fOutput);
        CHECK_EQ(pDisplay->m_driverVersion, pAdapter->GetDriverVersion());
    }

    // The adapters whose first output is "indirect" took their driver version by their own LUID.
    for (UINT i = 0; i < pEnumeration->GetAdapterCount(); ++i)
    {
        CDXGIAdapterLimited *pAdapter = pEnumeration->GetAdapterNoRef(i);
        if (pAdapter->GetOutputCount())
        {
            CHECK(pAdapter->GetDriverVersion() >= 1000);    // KMT_DRIVERVERSION_WDDM_1_0
            CHECK_EQ(pAdapter->GetDriverVersion(), Platform::GetAdapterDriverVersion(pAdapter->GetLuid()));
        }
    }
}

// Windows 7's path: the query is never made, no display is indirect, and the set is the machine's as before.
TEST(Indirect_WindowsSevenNeverAsks)
{
    FakeAdapterType fake(Platform::c_buildWin7Sp1, c_typeRdpIdd);
    FreshDisplaySet fresh;
    CHECK_EQ(fresh.hr, S_OK);
    if (!fresh.pSet)
        return;
    CHECK_EQ(s_cQueries, 0);
    for (UINT i = 0; i < fresh.pSet->GetDisplayCount(); ++i)
        CHECK(!fresh.pSet->Display(i)->IsIndirect());
    MilGraphicsAccelerationCaps caps;
    fresh.pSet->GetGraphicsAccelerationCaps(true, nullptr, &caps);
    CHECK_EQ(caps.fHasWDDMSupport, 1u);
}

// Where a display's adapter is opened from its DC: the DC's adapter, unless it is an indirect display adapter; then the
// adapter of the DXGI output with the display's name, so a name no output has finds none.
TEST(Indirect_RenderAdapterOfTheDC)
{
    DISPLAY_DEVICEW device;
    if (!FirstAttachedDisplay(&device))
    {
        printf("  no attached display, skipped\n");
        return;
    }
    HDC hdc = CreateDCW(nullptr, device.DeviceName, nullptr, nullptr);
    D3DKMT_OPENADAPTERFROMHDC fromDc = {};
    fromDc.hDc = hdc;
    if (!hdc || D3DKMTOpenAdapterFromHdc(&fromDc) < 0)
    {
        printf("  %ls has no adapter behind its DC, skipped\n", device.DeviceName);
        if (hdc)
            DeleteDC(hdc);
        return;
    }
    CloseAdapter(fromDc.hAdapter);

    UINT hAdapter = 0;
    LUID luid = {};
    {
        FakeAdapterType fake(Platform::c_build19041, c_typeVMware);
        CHECK_EQ(RemoteOutput::OpenRenderAdapter(device.DeviceName, hdc, &hAdapter, &luid), 0);
        CHECK_EQ(s_cQueries, 1);
        CHECK(SameLuid(luid, fromDc.AdapterLuid));
        if (hAdapter)
            CloseAdapter(hAdapter);
        hAdapter = 0;
        CHECK_EQ(RemoteOutput::OpenRenderAdapter(L"\\\\.\\DISPLAY99", hdc, &hAdapter, &luid), 0);
        if (hAdapter)
            CloseAdapter(hAdapter);
        hAdapter = 0;
    }
    {
        FakeAdapterType fake(Platform::c_build19041, c_typeRdpIdd);
        CHECK_EQ(RemoteOutput::OpenRenderAdapter(device.DeviceName, hdc, &hAdapter, &luid), 0);
        CHECK_EQ(s_cQueries, 1);
        CHECK(SameLuid(luid, fromDc.AdapterLuid));      // this machine's output is on its DC's adapter
        CHECK(hAdapter != 0);
        if (hAdapter)
            CloseAdapter(hAdapter);
        hAdapter = 0;
        CHECK_EQ(RemoteOutput::OpenRenderAdapter(L"\\\\.\\DISPLAY99", hdc, &hAdapter, &luid), c_statusNotFound);
    }
    {
        FakeAdapterType fake(Platform::c_buildWin7Sp1, c_typeRdpIdd);
        CHECK_EQ(RemoteOutput::OpenRenderAdapter(L"\\\\.\\DISPLAY99", hdc, &hAdapter, &luid), 0);
        CHECK_EQ(s_cQueries, 0);
        if (hAdapter)
            CloseAdapter(hAdapter);
    }
    DeleteDC(hdc);
}

// OpenDWM (../../docs/rdp-plan.md I4): a session composes before it has a display. Its targets fail with
// MILERR_DISPLAYSTATEINVALID while the display set has none, and that is no failed frame (five of them told dwm.exe that
// rendering had failed, which turned composition off). With displays it still counts, and so does any other failure.
TEST(Indirect_NoDisplayIsNoRenderFailure)
{
    CHECK(!CRenderTargetManager::IsFailedFrame(MILERR_DISPLAYSTATEINVALID, 0));
    CHECK(CRenderTargetManager::IsFailedFrame(MILERR_DISPLAYSTATEINVALID, 1));
    CHECK(CRenderTargetManager::IsFailedFrame(E_FAIL, 0));
    CHECK(CRenderTargetManager::IsFailedFrame(MILERR_NO_HARDWARE_DEVICE, 0));
    CHECK(!CRenderTargetManager::IsFailedFrame(S_OK, 0));
    CHECK(!CRenderTargetManager::IsFailedFrame(S_OK, 2));
}

namespace
{
// A DWM chain of an output: Windows 7's IDXGISwapChainDWM, and 19041's IDXGISwapChainDWM1 when it has one, each present
// recorded with its rectangles.
struct FakeDwmChain : IDXGISwapChainDWM
{
    struct Dwm1
    {
        const Platform::IDXGISwapChainDWM1Vtbl *lpVtbl;
        FakeDwmChain *pOwner;
    };

    LONG cRef = 1;
    bool fHasDwm1;
    Dwm1 dwm1;
    Platform::IDXGISwapChainDWM1Vtbl vtbl1 = {};
    UINT cQueries1 = 0;
    UINT cPresents = 0;         // Windows 7's
    UINT cPresentsDwm = 0;      // PresentDWM's
    UINT uLastFlags = 0;
    UINT cLastDirty = 0;
    bool fLastDirtyNull = false;
    RECT rgLastDirty[4] = {};

    explicit FakeDwmChain(bool fDwm1) : fHasDwm1(fDwm1)
    {
        vtbl1.QueryInterface = [](Platform::IDXGISwapChainDWM1 *This, REFIID riid, void **ppv) -> HRESULT {
            return Owner(This)->QueryInterface(riid, ppv);
        };
        vtbl1.AddRef = [](Platform::IDXGISwapChainDWM1 *This) -> ULONG { return Owner(This)->AddRef(); };
        vtbl1.Release = [](Platform::IDXGISwapChainDWM1 *This) -> ULONG { return Owner(This)->Release(); };
        vtbl1.PresentDWM = [](Platform::IDXGISwapChainDWM1 *This, UINT, UINT uFlags, UINT cDirty, const RECT *prgDirty,
                              UINT cScroll, const void *prgScroll, IUnknown *pResource, UINT uLast) -> HRESULT {
            FakeDwmChain *p = Owner(This);
            p->cPresentsDwm++;
            p->uLastFlags = uFlags;
            p->cLastDirty = cDirty;
            p->fLastDirtyNull = prgDirty == nullptr;
            for (UINT i = 0; i < cDirty && i < 4; i++)
                p->rgLastDirty[i] = prgDirty[i];
            return cScroll || prgScroll || pResource || uLast ? E_INVALIDARG : S_OK;
        };
        dwm1.lpVtbl = &vtbl1;
        dwm1.pOwner = this;
    }
    static FakeDwmChain *Owner(Platform::IDXGISwapChainDWM1 *This) { return reinterpret_cast<Dwm1 *>(This)->pOwner; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        *ppv = nullptr;
        if (IsEqualIID(riid, Platform::IID_IDXGISwapChainDWM1))
        {
            cQueries1++;
            if (!fHasDwm1)
                return E_NOINTERFACE;
            *ppv = &dwm1;
        }
        else if (IsEqualIID(riid, __uuidof(IUnknown)))
        {
            *ppv = static_cast<IUnknown *>(this);
        }
        else
        {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&cRef); }
    ULONG STDMETHODCALLTYPE Release() override { return InterlockedDecrement(&cRef); }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void *) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown *) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT *, void *) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID, void **) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDevice(REFIID, void **) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Present(UINT, UINT uFlags) override
    {
        cPresents++;
        uLastFlags = uFlags;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBuffer(UINT, REFIID, void **) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC *pDesc) override
    {
        memset(pDesc, 0, sizeof(*pDesc));
        pDesc->BufferDesc.Width = 1280;
        pDesc->BufferDesc.Height = 800;
        pDesc->BufferCount = 0;     // no buffers to wrap: the presents are what is tested
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT, UINT, UINT, DXGI_FORMAT, UINT) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC *) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput **) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS *) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT *) override { return E_NOTIMPL; }
};

bool SameRect(const RECT &a, LONG left, LONG top, LONG right, LONG bottom)
{
    return a.left == left && a.top == top && a.right == right && a.bottom == bottom;
}

// A CDWMSwapChain over fake, told whether its display is indirect, on build.
CDWMSwapChain *MakeChain(WarpTestDevice &warp, FakeDwmChain &fake, DWORD build, bool fIndirect)
{
    Platform::SetOsBuildForTests(build);
    CDWMSwapChain *pChain = nullptr;
    CHECK_EQ(CDWMSwapChain::Create(warp.pDevice->GetResourceManager(), &fake, 0, &pChain, LUID(), 0, 0, 0), S_OK);
    if (pChain)
        pChain->UseIndirectPresent(fIndirect);
    BindPlatformFakes();
    return pChain;
}
}

// PORT10 (../../docs/rdp-plan.md §8.8 2026-12-22): on 19041-19045 an indirect display's chain presents through
// IDXGISwapChainDWM1::PresentDWM with the frame's changed rectangles, clipped to the buffer, because the display's driver
// sends on only those; none when nothing changed (DXGI_PRESENT_DO_NOT_SEQUENCE). A test present keeps them. Every other
// chain, and every chain on Windows 7 and 10240, presents as Windows 7's did, and is never asked for the interface.
TEST(Indirect_PresentsWithDirtyRects)
{
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    const RECT rgDirty[3] = {{10, 20, 110, 220}, {1200, 700, 1400, 900}, {1300, 0, 1400, 10}};

    struct Case
    {
        DWORD build;
        bool fIndirect;
        bool fHasDwm1;
        bool fExpectDwm1;
    };
    const Case rgCases[] = {
        {Platform::c_buildWin7Sp1, true, true, false},
        {Platform::c_build10240, true, true, false},
        {Platform::c_build19041, false, true, false},
        {Platform::c_build19041, true, false, false},
        {Platform::c_build19041, true, true, true},
        {Platform::c_build19045, true, true, true},
    };
    for (const Case &c : rgCases)
    {
        FakeDwmChain fake(c.fHasDwm1);
        CDWMSwapChain *pChain = MakeChain(warp, fake, c.build, c.fIndirect);
        if (!pChain)
            continue;
        CHECK_EQ(fake.cQueries1, (c.fIndirect && c.build >= Platform::c_build19041) ? 1u : 0u);

        pChain->SetDirtyRects(rgDirty, 3);
        CHECK_EQ(pChain->CheckPresentState(), S_OK);
        CHECK_EQ(fake.cPresents, 1u);
        CHECK_EQ(fake.uLastFlags, static_cast<UINT>(DXGI_PRESENT_TEST));
        CHECK_EQ(pChain->Present(1, 0), S_OK);
        if (c.fExpectDwm1)
        {
            CHECK_EQ(fake.cPresents, 1u);
            CHECK_EQ(fake.cPresentsDwm, 1u);
            CHECK_EQ(fake.cLastDirty, 2u);
            CHECK(SameRect(fake.rgLastDirty[0], 10, 20, 110, 220));
            CHECK(SameRect(fake.rgLastDirty[1], 1200, 700, 1280, 800));

            pChain->SetDirtyRects(rgDirty, 0);
            CHECK_EQ(pChain->Present(1, DXGI_PRESENT_DO_NOT_SEQUENCE), S_OK);
            CHECK_EQ(fake.cPresentsDwm, 2u);
            CHECK_EQ(fake.uLastFlags, static_cast<UINT>(DXGI_PRESENT_DO_NOT_SEQUENCE));
            CHECK_EQ(fake.cLastDirty, 0u);
            CHECK(fake.fLastDirtyNull);
        }
        else
        {
            CHECK_EQ(fake.cPresents, 2u);
            CHECK_EQ(fake.cPresentsDwm, 0u);
            CHECK_EQ(fake.uLastFlags, 0u);
        }
        pChain->DestroyAndRelease();
        CHECK_EQ(fake.cRef, 1);     // the chain and its interface were released
    }
}
