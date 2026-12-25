// Host tests for dwmcore's re-implementation (docs/Plan.md, "Testing"). Runs on any x64 Windows; differential tests
// call the original dwmcore.dll through OrigDwmcore.

#include "Test.h"
#include "WPF.h"
#include "Instrumentation.h"
#include "CD3DModuleLoader.h"
#include "CD3DDeviceManager.h"
#include "CDisplayManager.h"
#include <string.h>
#include "FakeWin7Imports.h"


TestCase *g_pFirstTest;
int g_cFailures;

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);     // keep the output of a test that crashes

    // What _DllMainStartup does before anything else; and no debugger prompts from MilInstrumentationBreak.
    AvCreateProcessHeap();
    g_fDisableInstrumentationBreaks = true;
    BindPlatformFakes();     // PORT10: the shim's Windows 7 path with the fakes (FakeWin7Imports.cpp)

    // The D3D layer's locks, as DwmCoreDllMain's Startup and HwStartup make them (CMILFactory uses the device manager).
    CD3DModuleLoader::Startup();
    CD3DDeviceManager::Create();
    g_DisplayManager.Init();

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
