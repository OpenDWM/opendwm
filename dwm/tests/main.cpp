// Host tests for dwm.exe's re-implementation (docs/plan.md, "Testing"). Runs on any x64 Windows; differential tests
// call the original dwm.exe through OrigDwm.

#include "FakeDwm.h"
#include "Test.h"
#include "WPF.h"
#include "platform/ThemeSource.h"
#include <string.h>

TestCase *g_pFirstTest;
int g_cFailures;

int RunLpcClientChild(const char *pszPortName);    // PortTests.cpp

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);     // keep the output of a test that crashes

    // What _WinMainStartup does in dwm.exe.
    if (FAILED(AvCreateProcessHeap()))
        return 2;

    if (argc == 3 && strcmp(argv[1], "--lpc-client") == 0)
        return RunLpcClientChild(argv[2]);

    // The original's theme path: the differential tests compare OnThemeChanged's OpenThemeData calls, and the dev
    // box is Windows 10, where the File backend would be chosen. PlatformTests' ThemeSource_* switch it per test.
    ThemeSource::SetBackend(ThemeSource::BackendSystem);

    FakeDwm::BindPlatformFakes();
    FakeDwm::InstallStateDetours();
    FakeDwm::InstallHostDetours();
    FakeDwm::InstallUiDetours();

    // An optional argument runs only the tests whose name contains it.
    const char *pszFilter = argc > 1 ? argv[1] : nullptr;

    int cTests = 0;
    for (TestCase *pTest = g_pFirstTest; pTest; pTest = pTest->pNext)
    {
        if (pszFilter && !strstr(pTest->name, pszFilter))
            continue;
        int cFailuresBefore = g_cFailures;
        pTest->pfn();
        printf("%s %s\n", g_cFailures == cFailuresBefore ? "ok  " : "FAIL", pTest->name);
        ++cTests;
    }

    printf("\n%d tests, %d failed checks\n", cTests, g_cFailures);
    return g_cFailures ? 1 : 0;
}
