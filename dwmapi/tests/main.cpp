// Host tests for dwmapi.dll's re-implementation (docs/plan.md, "Testing"). Runs on any x64 Windows; differential tests
// call the original dwmapi.dll through OrigDwmapi.

#include "Instrumentation.h"
#include "Test.h"
#include "WPF.h"
#include <string.h>
#include "platform/Platform.h"

TestCase *g_pFirstTest;
int g_cFailures;

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);     // keep the output of a test that crashes

    // What dwmapi.dll's entry point and DllMain do before any of its code runs.
    if (FAILED(AvCreateProcessHeap()))
        return 2;
    MilDisableInstrumentationBreaks();
    // PORT10: the import shim's Windows 7 path; the tests patch its slots as they patch import slots (Fakes.cpp).
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);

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
