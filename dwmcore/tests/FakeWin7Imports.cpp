// Fakes of the Windows 7 private user32/gdi32 entry points (src/PrivateImports.h) for the host tests, which link the
// dwmcore objects without src/import's libraries. They record their calls for the tests.

#include "FakeWin7Imports.h"

FakeWin7Imports g_fakeWin7Imports;

// PORT10: the platform layer's import shim (src/platform/Imports.cpp) defines the imports that 10240 lacks, so their
// fakes are named FakeImport_<import> and bound into the platform layer's slots (BindPlatformFakes): the shim's
// Windows 7 path then calls them, as the original calls its imports.

extern "C" BOOL WINAPI FakeImport_SfmDxSetSwapChainStats(const UINT64 *phSwapChain, const SFMDX_SWAPCHAIN_STATS *pStats)
{
    InterlockedIncrement(&g_fakeWin7Imports.cSetSwapChainStats);
    g_fakeWin7Imports.lastSwapChain = *phSwapChain;
    g_fakeWin7Imports.lastStats = *pStats;
    return TRUE;
}

extern "C" BOOL WINAPI DwmHLsurfSetUpdatedId(UINT64 hSurface, const UINT64 *pUpdateId)
{
    UNREFERENCED_PARAMETER(hSurface);
    UNREFERENCED_PARAMETER(pUpdateId);
    InterlockedIncrement(&g_fakeWin7Imports.cSetUpdatedId);
    return TRUE;
}

extern "C" UINT WINAPI DwmQueryCompositionId()
{
    return g_fakeWin7Imports.compositionId;
}

extern "C" UINT WINAPI DrvQueryAdapterPopulationUniqueness()
{
    return g_fakeWin7Imports.adaptersUniqueness;
}

extern "C" ULONG WINAPI GdiEntry13()
{
    return g_fakeWin7Imports.displayUniqueness;
}

extern "C" BOOL WINAPI FakeImport_SfmDxOpenSwapChain(const UINT64 *, UINT *, SFMDX_SWAPCHAIN_DATA *, UINT64 *) { return FALSE; }
extern "C" BOOL WINAPI FakeImport_SfmDxReleaseSwapChain(const UINT64 *, BOOL) { return TRUE; }
extern "C" BOOL WINAPI FakeImport_SfmDxSetSwapChainBindingStatus(const UINT64 *, BOOL) { return TRUE; }
extern "C" BOOL WINAPI FakeImport_SfmDxQuerySwapChainBindingStatus(const UINT64 *, BOOL *pfBound, ULONG *pcPending)
{
    *pfBound = FALSE;
    *pcPending = 0;
    return TRUE;
}
extern "C" void WINAPI FakeImport_SfmDxReportPendingBindingsToDwm() {}
extern "C" BOOL WINAPI DwmGetDxRgn(UINT64, UINT, HRGN *phrgn)
{
    *phrgn = nullptr;
    return FALSE;
}
extern "C" BOOL WINAPI DwmHLSurfSetSignalOnDirty(UINT64, UINT64, UINT64, UINT) { return TRUE; }
extern "C" BOOL WINAPI DwmGetSurfaceData(UINT64, void *) { return FALSE; }
extern "C" BOOL WINAPI DwmGetRedirectionStyle(UINT64, void *) { return FALSE; }
extern "C" BOOL WINAPI FakeImport_DwmHLSurfGetDirtyRgn(UINT64, UINT64, HRGN *, HRGN *, UINT64 *) { return FALSE; }
extern "C" BOOL WINAPI DwmHLSurfOpenCompositorRef(UINT64) { return TRUE; }
extern "C" BOOL WINAPI DwmHLSurfCloseCompositorRef(UINT64) { return TRUE; }
extern "C" BOOL WINAPI FakeImport_DwmGetNotificationTokens(UINT, UINT *pcTokens, BYTE *)
{
    *pcTokens = 0;
    return TRUE;
}

#include <stdio.h>
#include "platform/Platform.h"

void BindPlatformFakes()
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    struct
    {
        const char *pszName;
        void *pfn;
    } rgFakes[] = {
        {"SfmDxSetSwapChainStats", (void *)&FakeImport_SfmDxSetSwapChainStats},
        {"SfmDxOpenSwapChain", (void *)&FakeImport_SfmDxOpenSwapChain},
        {"SfmDxReleaseSwapChain", (void *)&FakeImport_SfmDxReleaseSwapChain},
        {"SfmDxSetSwapChainBindingStatus", (void *)&FakeImport_SfmDxSetSwapChainBindingStatus},
        {"SfmDxQuerySwapChainBindingStatus", (void *)&FakeImport_SfmDxQuerySwapChainBindingStatus},
        {"SfmDxReportPendingBindingsToDwm", (void *)&FakeImport_SfmDxReportPendingBindingsToDwm},
        {"DwmGetNotificationTokens", (void *)&FakeImport_DwmGetNotificationTokens},
        {"DwmHLSurfGetDirtyRgn", (void *)&FakeImport_DwmHLSurfGetDirtyRgn},
    };
    for (auto &fake : rgFakes)
    {
        void **ppSlot = Platform::SlotForTests(fake.pszName);
        if (ppSlot)
            *ppSlot = fake.pfn;
        else
            printf("  no platform binding %s", fake.pszName);
    }
}
