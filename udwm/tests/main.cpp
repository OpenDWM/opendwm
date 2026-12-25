// Host tests for uDWM's re-implementation (docs/Plan.md, "Testing"). Runs on any Windows: dwmcore is replaced
// by FakeDwmcore, and CDesktopManager by a zeroed instance holding only what lower layers read.

#include "Test.h"
#include "TestEnv.h"
#include "CDesktopManager.h"
#include "FakeDwmcore.h"
#include "FakeUser32.h"
#include "platform/ThemeSource.h"

// uDWM.dll imports comctl32 v6's LoadIconWithScaleDown (CWindowIconic); dwm.exe's manifest selects v6, so the
// test executable asks for it too.
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' "                         "version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'\"")

TestCase *g_pFirstTest;
int g_cFailures;

void SetGlobalTime(double t)
{
    CDesktopManager::s_pDesktopManagerInstance->m_globalTime = t;
}

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);     // keep the output of a test that crashes
    if (FAILED(AvCreateProcessHeap()))
        return 1;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    // The system theme unless a test asks for the file (TopLevelWindowTests ThemeSource_*): the host is Windows 10.
    ThemeSource::SetBackend(ThemeSource::BackendSystem);

    CDesktopManager *pDesktop = HeapNew<CDesktopManager>();
    CDesktopManager::s_pDesktopManagerInstance = pDesktop;
    pDesktop->m_pChannel = g_pFakeChannel;
    pDesktop->m_marshalType = MilMarshalType::CrossThread;
    pDesktop->m_dpiScaleX = 1.0;   // set by Initialize, which the tests don't run
    pDesktop->m_dpiScaleY = 1.0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pDesktop->m_pWICFactory))))
    {
        printf("WIC is not available\n");
        return 1;
    }

    int cTests = 0;
    for (TestCase *pTest = g_pFirstTest; pTest; pTest = pTest->pNext)
    {
        int cFailuresBefore = g_cFailures;
        FakeDwmcore::Reset();
        FakeUser32::Reset();
        SetGlobalTime(0.0);
        pTest->pfn();
        if (FakeDwmcore::Overflowed())
        {
            printf("  FAILED: the test made more dwmcore calls or handles than FakeDwmcore records\n");
            ++g_cFailures;
        }
        printf("%s %s\n", g_cFailures == cFailuresBefore ? "ok  " : "FAIL", pTest->name);
        ++cTests;
    }

    printf("\n%d tests, %d failed checks\n", cTests, g_cFailures);
    return g_cFailures ? 1 : 0;
}
