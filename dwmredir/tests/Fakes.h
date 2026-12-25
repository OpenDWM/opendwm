#pragma once

// The ordered trace of outward calls and fake imports. A fake replaces an import in this executable (dwmredir_core calls
// through this executable's import table), and records its arguments.

#include <windows.h>

namespace Fakes
{
    void Reset();
    void Add(const char *pszFormat, ...);
    const char *Text();

    // Points this executable's import of pszName at pfn and returns what it pointed at, or nullptr if there is none.
    void *SetOwnImport(const char *pszName, void *pfn);

    // One import replaced until the end of the scope.
    class Scoped
    {
    public:
        Scoped(const char *pszDll, const char *pszName, void *pfn);
        ~Scoped();

        Scoped(const Scoped &) = delete;
        Scoped &operator=(const Scoped &) = delete;

    private:
        const char *m_pszName;
        void *m_pfnOwn;
    };
}
