// PORT10: the kernel's numbers of the window attributes (Attributes.h). The tables are data, one file per build
// (Attributes<build>.inl), listed in c_rgTables below.

#include "platform/Attributes.h"

#include "LocalApi.h"
#include "platform/Platform.h"

namespace
{
struct AttributeRow
{
    DWORD dwAttribute;          // DWMWINDOWATTRIBUTE
    DWORD dwKernelAttribute;    // the build's WINDOWCOMPOSITIONATTRIB
};

// ---- The tables: one file per build ---------------------------------------------------------------------------------
#include "platform/Attributes10240.inl"
#include "platform/Attributes19041.inl"

struct AttributeTable
{
    DWORD minBuild;
    DWORD maxBuild;
    const AttributeRow *pRows;
    UINT cRows;
};

// Each build's table, with the builds it was read from. A build is added here with its Attributes<build>.inl.
const AttributeTable c_rgTables[] =
{
    { 10240, 10240, c_rgAttributes10240, ARRAYSIZE(c_rgAttributes10240) },
    { 19041, 19045, c_rgAttributes19041, ARRAYSIZE(c_rgAttributes19041) },
};
}

bool Platform::WindowAttributeToKernel(DWORD dwAttribute, DWORD *pdwKernelAttribute)
{
    if (IsWin7())
    {
        WINDOWCOMPOSITIONATTRIB attrib;
        if (!DWMWA_To_WCS(dwAttribute, &attrib))
            return false;
        *pdwKernelAttribute = attrib;
        return true;
    }
    const DWORD build = GetOsBuild();
    for (const AttributeTable &table : c_rgTables)
    {
        if (build < table.minBuild || build > table.maxBuild)
            continue;
        for (UINT i = 0; i < table.cRows; ++i)
        {
            if (table.pRows[i].dwAttribute == dwAttribute)
            {
                *pdwKernelAttribute = table.pRows[i].dwKernelAttribute;
                return true;
            }
        }
    }
    return false;
}
