// Host tests for rdsdwmdr.dll's re-implementation (docs/plan.md, "Testing"). Runs on any x64 Windows; differential
// tests call 10240's rdsdwmdr.dll through OrigRdsdwmdr, both sides on the fakes of Fakes.h.

#include "Fakes.h"
#include "OrigRdsdwmdr.h"
#include "Test.h"
#include "platform/Platform.h"

#include <string.h>

TestCase *g_pFirstTest;
int g_cFailures;

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);     // keep the output of a test that crashes

    // The original's build: frame escapes and gdi32's ordinals (the Windows 7 tests switch and switch back).
    Platform::SetOsBuildForTests(Platform::c_build10240);
    if (!OrigRdsdwmdr::Attach())
        return 2;
    Fakes::Install();

    // An optional argument runs only the tests whose name contains it.
    const char *pszFilter = argc > 1 ? argv[1] : nullptr;

    int cTests = 0;
    for (TestCase *pTest = g_pFirstTest; pTest; pTest = pTest->pNext)
    {
        if (pszFilter && !strstr(pTest->name, pszFilter))
            continue;
        Fakes::ResetScript();
        int cFailuresBefore = g_cFailures;
        pTest->pfn();
        printf("%s %s\n", g_cFailures == cFailuresBefore ? "ok  " : "FAIL", pTest->name);
        ++cTests;
    }

    printf("\n%d tests, %d failed checks\n", cTests, g_cFailures);
    return g_cFailures ? 1 : 0;
}
