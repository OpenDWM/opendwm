#pragma once

// The ordered trace of outward calls and fake imports (docs/plan.md, "Testing"). A fake replaces an import in the
// original (OrigDwmapi::SetImport) and in this executable (dwmapi_core calls through this executable's import table), so
// one script can run on both and the traces can be compared. A fake records its arguments and can be told to fail.
// Copied from ../dwm/tests/Fakes.h.

#include <windows.h>

namespace Fakes
{
    void Reset();
    void Add(const char *pszFormat, ...);
    const char *Text();

    // Points this executable's import of pszName (normal or delay-loaded) at pfn and returns what it pointed at, or
    // nullptr if there is none.
    void *SetOwnImport(const char *pszName, void *pfn);

    // One import replaced on both sides until the end of the scope.
    class Scoped
    {
    public:
        Scoped(const char *pszDll, const char *pszName, void *pfn);
        ~Scoped();

        Scoped(const Scoped &) = delete;
        Scoped &operator=(const Scoped &) = delete;

    private:
        const char *m_pszDll;
        const char *m_pszName;
        void *m_pfnOrig;
        void *m_pfnOwn;
    };

    // Runs fnOrig and fnOurs, each from an empty trace, and fails the test if the traces differ.
    bool SameTrace(const char *pszTest, void (*fnOrig)(void *), void (*fnOurs)(void *), void *pv);

    template <typename TOrig, typename TOurs>
    bool CompareTraces(const char *pszTest, TOrig orig, TOurs ours)
    {
        struct Both
        {
            TOrig *pOrig;
            TOurs *pOurs;
        } both = {&orig, &ours};
        return SameTrace(
            pszTest, [](void *pv) { (*static_cast<Both *>(pv)->pOrig)(); },
            [](void *pv) { (*static_cast<Both *>(pv)->pOurs)(); }, &both);
    }
}
