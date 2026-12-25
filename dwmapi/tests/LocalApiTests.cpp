// The exports that answer from win32k or from this process alone, against the original,
// exhaustively. win32k, the registry, the DC and NtQuerySystemInformation are fakes that record their arguments; the
// pure functions (the attribute map, the colorization blend) are compared value by value.

#include <windows.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ApiDiff.h"
#include "Assessor.h"
#include "Colorization.h"
#include "Exports.h"
#include "LocalApi.h"
#include "LpcTypes.h"
#include "Test.h"
#include "Win32kPrivate.h"

using ApiDiff::Side;
using Fakes::Scoped;

namespace
{
    // ---- win32k ---------------------------------------------------------------------------------------------------

    BOOL s_fComposited;

    BOOL WINAPI FakeIsThreadDesktopComposited()
    {
        Fakes::Add("IsThreadDesktopComposited");
        return s_fComposited;
    }

    BOOL s_fWcaResult = TRUE;
    DWORD s_dwWcaError;

    BOOL WcaCall(const char *pszName, HWND hwnd, WINDOWCOMPOSITIONATTRIBDATA *pData)
    {
        Fakes::Add("%s %p attrib=%lu pv=%p cb=%lu", pszName, hwnd, (DWORD)pData->Attrib, pData->pvData, pData->cbData);
        SetLastError(s_dwWcaError);
        return s_fWcaResult;
    }

    BOOL WINAPI FakeGetWindowCompositionAttribute(HWND hwnd, WINDOWCOMPOSITIONATTRIBDATA *pData)
    {
        return WcaCall("GetWindowCompositionAttribute", hwnd, pData);
    }

    BOOL WINAPI FakeSetWindowCompositionAttribute(HWND hwnd, WINDOWCOMPOSITIONATTRIBDATA *pData)
    {
        return WcaCall("SetWindowCompositionAttribute", hwnd, pData);
    }

    // ---- registry -------------------------------------------------------------------------------------------------

    const HKEY c_hkeyFake = (HKEY)(ULONG_PTR)0x4B4559;

    const char *KeyName(HKEY hKey)
    {
        if (hKey == HKEY_CURRENT_USER)
            return "HKCU";
        if (hKey == HKEY_LOCAL_MACHINE)
            return "HKLM";
        if (hKey == c_hkeyFake)
            return "key";
        return hKey ? "?" : "null";
    }

    LSTATUS s_statusGetHkcu, s_statusGetHklm;   // RegGetValueW, per key
    DWORD s_dwGetHkcu, s_dwGetHklm;
    LSTATUS s_statusOpen;                       // RegOpenKeyExW, RegCreateKeyExW
    LSTATUS s_statusSet;                        // RegSetValueExW
    int s_iQueryFail = -1;                      // RegQueryValueExW: the call (0-based) that fails
    LSTATUS s_statusQueryFail;
    int s_cQueries;

    LSTATUS WINAPI FakeRegGetValueW(HKEY hKey, LPCWSTR pszSubKey, LPCWSTR pszValue, DWORD dwFlags, LPDWORD pdwType,
                                    PVOID pvData, LPDWORD pcbData)
    {
        Fakes::Add("RegGetValueW %s %ls %ls 0x%X type=%p cb=%lu", KeyName(hKey), pszSubKey, pszValue, dwFlags, pdwType,
                   pcbData ? *pcbData : 0);
        LSTATUS status = hKey == HKEY_CURRENT_USER ? s_statusGetHkcu : s_statusGetHklm;
        if (pvData)
            *(DWORD *)pvData = status == ERROR_SUCCESS ? (hKey == HKEY_CURRENT_USER ? s_dwGetHkcu : s_dwGetHklm) : 0;
        return status;
    }

    LSTATUS WINAPI FakeRegOpenKeyExW(HKEY hKey, LPCWSTR pszSubKey, DWORD dwOptions, REGSAM sam, PHKEY phResult)
    {
        Fakes::Add("RegOpenKeyExW %s %ls %lu 0x%X", KeyName(hKey), pszSubKey, dwOptions, sam);
        *phResult = s_statusOpen == ERROR_SUCCESS ? c_hkeyFake : nullptr;
        return s_statusOpen;
    }

    LSTATUS WINAPI FakeRegQueryValueExW(HKEY hKey, LPCWSTR pszValue, LPDWORD pdwReserved, LPDWORD pdwType, LPBYTE pbData,
                                        LPDWORD pcbData)
    {
        Fakes::Add("RegQueryValueExW %s %ls %p type=%p cb=%lu", KeyName(hKey), pszValue, pdwReserved, pdwType,
                   pcbData ? *pcbData : 0);
        int i = s_cQueries++;
        if (i == s_iQueryFail)
            return s_statusQueryFail;
        if (pbData)
            *(DWORD *)pbData = 0x11223300 + (DWORD)i;
        return ERROR_SUCCESS;
    }

    LSTATUS WINAPI FakeRegCloseKey(HKEY hKey)
    {
        Fakes::Add("RegCloseKey %s", KeyName(hKey));
        return ERROR_SUCCESS;
    }

    LSTATUS WINAPI FakeRegCreateKeyExW(HKEY hKey, LPCWSTR pszSubKey, DWORD dwReserved, LPWSTR pszClass, DWORD dwOptions,
                                       REGSAM sam, const SECURITY_ATTRIBUTES *pSecurity, PHKEY phResult,
                                       LPDWORD pdwDisposition)
    {
        Fakes::Add("RegCreateKeyExW %s %ls %lu %p %lu 0x%X %p %p", KeyName(hKey), pszSubKey, dwReserved, pszClass,
                   dwOptions, sam, pSecurity, pdwDisposition);
        *phResult = s_statusOpen == ERROR_SUCCESS ? c_hkeyFake : nullptr;
        return s_statusOpen;
    }

    LSTATUS WINAPI FakeRegSetValueExW(HKEY hKey, LPCWSTR pszValue, DWORD dwReserved, DWORD dwType, const BYTE *pbData,
                                      DWORD cbData)
    {
        Fakes::Add("RegSetValueExW %s %ls %lu %lu 0x%X %lu", KeyName(hKey), pszValue, dwReserved, dwType,
                   *(const DWORD *)pbData, cbData);
        return s_statusSet;
    }

    struct RegistryFakes
    {
        Scoped getValue{"KERNEL32.dll", "RegGetValueW", (void *)&FakeRegGetValueW};
        Scoped open{"ADVAPI32.dll", "RegOpenKeyExW", (void *)&FakeRegOpenKeyExW};
        Scoped query{"ADVAPI32.dll", "RegQueryValueExW", (void *)&FakeRegQueryValueExW};
        Scoped close{"ADVAPI32.dll", "RegCloseKey", (void *)&FakeRegCloseKey};
        Scoped create{"ADVAPI32.dll", "RegCreateKeyExW", (void *)&FakeRegCreateKeyExW};
        Scoped set{"ADVAPI32.dll", "RegSetValueExW", (void *)&FakeRegSetValueExW};
    };

    // ---- system information ---------------------------------------------------------------------------------------

    NTSTATUS s_statusQuerySystem;
    ULONG s_cbPage = 4096;
    ULONG s_cPhysicalPages = 0x40000;
    bool s_fRecordQuerySystem = true;

    NTSTATUS NTAPI FakeNtQuerySystemInformation(ULONG infoClass, PVOID pv, ULONG cb, PULONG pcbReturned)
    {
        if (s_fRecordQuerySystem)
            Fakes::Add("NtQuerySystemInformation %lu cb=%lu %p", infoClass, cb, pcbReturned);
        if (s_statusQuerySystem >= 0 && infoClass == 0 && cb >= 0x10)
        {
            memset(pv, 0, cb);
            static_cast<ULONG *>(pv)[2] = s_cbPage;
            static_cast<ULONG *>(pv)[3] = s_cPhysicalPages;
        }
        return s_statusQuerySystem;
    }

    // ---- DC and work area -----------------------------------------------------------------------------------------

    const HDC c_hdcFake = (HDC)(ULONG_PTR)0x4443;
    bool s_fGetDc = true;
    int s_dpiX = 96, s_dpiY = 96;
    BOOL s_fWorkArea = TRUE;
    RECT s_rcWork = {0, 0, 1024, 738};

    HDC WINAPI FakeGetDC(HWND hwnd)
    {
        Fakes::Add("GetDC %p", hwnd);
        return s_fGetDc ? c_hdcFake : nullptr;
    }

    int WINAPI FakeGetDeviceCaps(HDC hdc, int index)
    {
        Fakes::Add("GetDeviceCaps %p %d", hdc, index);
        return index == LOGPIXELSX ? s_dpiX : index == LOGPIXELSY ? s_dpiY : 0;
    }

    int WINAPI FakeReleaseDC(HWND hwnd, HDC hdc)
    {
        Fakes::Add("ReleaseDC %p %p", hwnd, hdc);
        return 1;
    }

    int WINAPI FakeMulDiv(int a, int b, int c)
    {
        // The real MulDiv: rounded, -1 on a zero divisor or an overflow.
        int r;
        if (c == 0)
        {
            r = -1;
        }
        else
        {
            LONGLONG p = (LONGLONG)a * b;
            LONGLONG q = ((p < 0) != (c < 0) ? p - c / 2 : p + c / 2) / c;
            r = (q > INT_MAX || q < INT_MIN) ? -1 : (int)q;
        }
        Fakes::Add("MulDiv %d %d %d -> %d", a, b, c, r);
        return r;
    }

    BOOL WINAPI FakeSystemParametersInfoW(UINT uiAction, UINT uiParam, PVOID pv, UINT fWinIni)
    {
        Fakes::Add("SystemParametersInfoW 0x%X %u %u", uiAction, uiParam, fWinIni);
        if (s_fWorkArea && uiAction == SPI_GETWORKAREA)
            *static_cast<RECT *>(pv) = s_rcWork;
        return s_fWorkArea;
    }

    // ---- recording helpers ----------------------------------------------------------------------------------------

    template <typename TFn>
    void Call(const Side &side, const char *pszWhat, TFn fn)
    {
        LONG mark = side.Mark();
        HRESULT hr = fn();
        Fakes::Add("%s -> 0x%08X", pszWhat, hr);
        side.AddCaptures(mark);
    }
}

TEST(Diff_CompositionState)
{
    if (!ApiDiff::Load())
        return;
    Scoped composited("USER32.dll", "IsThreadDesktopComposited", (void *)&FakeIsThreadDesktopComposited);
    // #144 and #128: win32k's answer as it is (any BOOL value), null is E_INVALIDARG with each side's capture form.
    ApiDiff::Compare("Diff_CompositionState", [](const Side &side)
    {
        auto pfnEnabled = side.Export(144, DwmIsCompositionEnabled);
        auto pfnDxgi = side.Export(128, DwmpDxgiIsThreadDesktopComposited);
        const BOOL rgf[] = {FALSE, TRUE, 7};
        for (BOOL f : rgf)
        {
            s_fComposited = f;
            BOOL fOut = 0x55;
            Call(side, "DwmIsCompositionEnabled", [&] { return pfnEnabled(&fOut); });
            Fakes::Add("  out %d", fOut);
            fOut = 0x55;
            Call(side, "DwmpDxgiIsThreadDesktopComposited", [&] { return pfnDxgi(&fOut); });
            Fakes::Add("  out %d", fOut);
        }
        Call(side, "DwmIsCompositionEnabled null", [&] { return pfnEnabled(nullptr); });
        Call(side, "DwmpDxgiIsThreadDesktopComposited null", [&] { return pfnDxgi(nullptr); });
    });
}

TEST(Diff_DWMWA_To_WCS)
{
    if (!ApiDiff::Load())
        return;
    // A pure function: every value up to past the private range, and the edges of the dword.
    typedef BOOL(__fastcall * PFN)(DWORD, WINDOWCOMPOSITIONATTRIB *);
    PFN pfnOrig = OrigDwmapi::Function<PFN>(0x7FF70F61060);
    int cDiffs = 0;
    auto check = [&](DWORD dw)
    {
        WINDOWCOMPOSITIONATTRIB a = (WINDOWCOMPOSITIONATTRIB)0x5555, b = (WINDOWCOMPOSITIONATTRIB)0x5555;
        BOOL fa = pfnOrig(dw, &a), fb = DWMWA_To_WCS(dw, &b);
        if (fa != fb || a != b)
        {
            if (cDiffs++ < 5)
                printf("  DWMWA_To_WCS(0x%lX): orig %d %lu, ours %d %lu\n", dw, fa, (DWORD)a, fb, (DWORD)b);
        }
    };
    for (DWORD dw = 0; dw <= 0x10010; ++dw)
        check(dw);
    const DWORD rgEdges[] = {0x1FFFF, 0x20000, 0x7FFFFFFF, 0x80000000, 0x80010000, 0xFFFF0000, 0xFFFFFFFF};
    for (DWORD dw : rgEdges)
        check(dw);
    CHECK_EQ(cDiffs, 0);
}

TEST(Diff_WindowAttributes)
{
    if (!ApiDiff::Load())
        return;
    Scoped get("USER32.dll", "GetWindowCompositionAttribute", (void *)&FakeGetWindowCompositionAttribute);
    Scoped set("USER32.dll", "SetWindowCompositionAttribute", (void *)&FakeSetWindowCompositionAttribute);
    // Every attribute around the mapped ranges x sizes around 4 x null and non-null buffers: what reaches win32k and
    // the result. Then win32k's failures: an error code, none (S_OK), and a negative one (passed through).
    // PROTOCOL 1.2: a set of DWMWA_FLIP3D_POLICY that passes the checks goes to a window property instead of win32k;
    // Protocol_12_Flip3DPolicy pins its results.
    ApiDiff::Compare("Diff_WindowAttributes", [](const Side &side)
    {
        auto pfnGet = side.Export(142, DwmGetWindowAttribute);
        auto pfnSet = side.Export(152, DwmSetWindowAttribute);
        HWND hwnd = (HWND)(ULONG_PTR)0x10AB0;
        DWORD rgdw[4] = {};
        const DWORD rgAttributes[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 0xFFFF, 0x10000, 0x10001,
                                      0x10002, 0x10003, 0x10004, 0xFFFFFFFF};
        const DWORD rgcb[] = {0, 3, 4, 5, 16};
        s_fWcaResult = TRUE;
        s_dwWcaError = 0;
        for (DWORD dwAttribute : rgAttributes)
        {
            for (DWORD cb : rgcb)
            {
                for (int iPv = 0; iPv < 2; ++iPv)
                {
                    void *pv = iPv ? rgdw : nullptr;
                    char sz[96];
                    sprintf_s(sz, "get 0x%lX cb=%lu pv=%d", dwAttribute, cb, iPv);
                    Call(side, sz, [&] { return pfnGet(hwnd, dwAttribute, pv, cb); });
                    if (dwAttribute == DWMWA_FLIP3D_POLICY && pv && cb >= 4)
                        continue;
                    sz[0] = 's';
                    Call(side, sz, [&] { return pfnSet(hwnd, dwAttribute, pv, cb); });
                }
            }
        }

        const DWORD rgErrors[] = {ERROR_INVALID_WINDOW_HANDLE, 0, ERROR_ACCESS_DENIED, 0x80004005, 0x8000FFFF, 0x12345};
        s_fWcaResult = FALSE;
        for (DWORD dwError : rgErrors)
        {
            s_dwWcaError = dwError;
            Call(side, "get failing", [&] { return pfnGet(nullptr, 1, rgdw, 4); });
            Call(side, "set failing", [&] { return pfnSet(nullptr, 2, rgdw, 4); });
        }
        s_fWcaResult = TRUE;
        s_dwWcaError = 0;
    });
}

TEST(Diff_Assessment)
{
    if (!ApiDiff::Load())
        return;
    Scoped query("ntdll.dll", "NtQuerySystemInformation", (void *)&FakeNtQuerySystemInformation);
    Scoped write("ntdll.dll", "EtwEventWrite", (void *)&ApiDiff::FakeEtwEventWrite);

    // The checks, with ETW on and off.
    ApiDiff::Compare("Diff_Assessment checks", [](const Side &side)
    {
        auto pfn = side.Export(118, DwmpGetAssessment);
        for (int iEtw = 0; iEtw < 2; ++iEtw)
        {
            side.EnableEtw(iEtw != 0);
            _DWM_ASSESSMENT_INPUT input = {0x28, 0, TRUE, 1, 1024 * 768, 4, 1024, 768, 5000, 256 << 20};
            BOOL f = 0x55;
            Call(side, "null result", [&] { return pfn(&input, nullptr); });
            Call(side, "null input", [&] { return pfn(nullptr, &f); });
            const DWORD rgcb[] = {0, 0x27, 0x28, 0x29, 0x1000};
            for (DWORD cb : rgcb)
            {
                input.cbSize = cb;
                f = 0x55;
                Call(side, "cbSize", [&] { return pfn(&input, &f); });
                Fakes::Add("  cb=0x%lX out %d", cb, f);
            }
            input.cbSize = 0x28;
            input.dwVersion = 1;
            f = 0x55;
            Call(side, "version 1", [&] { return pfn(&input, &f); });
            Fakes::Add("  out %d", f);
        }
        side.EnableEtw(false);
    });

    // The score over a grid: display sizes (4:3 and not), transparency, display counts, bandwidth swept finely around
    // the GPU budget, video memory around the need, and the system memory around 512 MB. Recorded as one bit per call.
    struct Display
    {
        UINT cx, cy, cDisplays;
    };
    static const Display c_rgDisplays[] = {
        {640, 480, 1}, {800, 600, 1}, {1024, 768, 1}, {1280, 1024, 1}, {1366, 768, 1}, {1920, 1080, 1},
        {1920, 1200, 2}, {2560, 1600, 2}, {768, 1024, 1}, {0, 0, 1}, {1, 0, 3}, {4000, 3000, 2},
    };
    static const UINT c_rgVideoMemory[] = {0, 8 << 20, 32 << 20, 64 << 20, 128 << 20, 512u << 20, 0xFFFFFFFF};
    struct SystemMemory
    {
        NTSTATUS status;
        ULONG cbPage, cPages;
    };
    static const SystemMemory c_rgSystemMemory[] = {
        {0, 4096, 0x20000}, {0, 4096, 0x20001}, {0, 4096, 0x1FFFF}, {0, 8192, 0x10001}, {0, 0, 0x100000},
        {(NTSTATUS)0xC0000004, 4096, 0x100000}, {0, 3, 0xFFFFFFFF},
    };
    ApiDiff::Compare("Diff_Assessment grid", [](const Side &side)
    {
        auto pfn = side.Export(118, DwmpGetAssessment);
        char szBits[1200];
        // One line per row: the calls that reach CheckSystemMemory show in the bits ('1' needs it to pass).
        s_fRecordQuerySystem = false;
        for (const SystemMemory &memory : c_rgSystemMemory)
        {
            s_statusQuerySystem = memory.status;
            s_cbPage = memory.cbPage;
            s_cPhysicalPages = memory.cPages;
            for (const Display &display : c_rgDisplays)
            {
                for (UINT cbVideo : c_rgVideoMemory)
                {
                    int cch = 0;
                    for (int fTransparency = 0; fTransparency < 2; ++fTransparency)
                    {
                        for (UINT uBandwidth = 0; uBandwidth <= 60000; uBandwidth += uBandwidth < 4000 ? 97 : 1013)
                        {
                            _DWM_ASSESSMENT_INPUT input = {0x28, 0, (BOOL)fTransparency, display.cDisplays,
                                                           display.cx * display.cy * display.cDisplays, 4,
                                                           display.cx, display.cy, uBandwidth, cbVideo};
                            BOOL f = 0x55;
                            HRESULT hr = pfn(&input, &f);
                            szBits[cch++] = hr != S_OK ? 'E' : f == TRUE ? '1' : f == FALSE ? '0' : '?';
                        }
                    }
                    szBits[cch] = 0;
                    Fakes::Add("%lux%lu x%u vm=0x%X: %s", display.cx, display.cy, display.cDisplays, cbVideo, szBits);
                }
            }
        }
        s_statusQuerySystem = 0;
        s_fRecordQuerySystem = true;
    });

    // Fields at their extremes: the 32-bit pixel arithmetic wraps, bytes per pixel 0, huge bandwidth.
    ApiDiff::Compare("Diff_Assessment extremes", [](const Side &side)
    {
        auto pfn = side.Export(118, DwmpGetAssessment);
        s_cbPage = 4096;
        s_cPhysicalPages = 0x100000;
        const UINT rgValues[] = {0, 1, 2, 3, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x10000, 0x55555555};
        for (int iField = 2; iField < 10; ++iField)
        {
            for (UINT value : rgValues)
            {
                _DWM_ASSESSMENT_INPUT input = {0x28, 0, TRUE, 1, 1024 * 768, 4, 1024, 768, 5000, 256 << 20};
                reinterpret_cast<UINT *>(&input)[iField] = value;
                BOOL f = 0x55;
                HRESULT hr = pfn(&input, &f);
                Fakes::Add("field %d = 0x%X -> 0x%08X %d", iField, value, hr, f);
            }
        }
    });
}

TEST(Diff_AssessmentUsage)
{
    if (!ApiDiff::Load())
        return;
    RegistryFakes registry;
    Scoped write("ntdll.dll", "EtwEventWrite", (void *)&ApiDiff::FakeEtwEventWrite);
    // #119 over HKCU/HKLM statuses and values; #120 over usages and registry failures. ETW on.
    ApiDiff::Compare("Diff_AssessmentUsage", [](const Side &side)
    {
        auto pfnGet = side.Export(119, DwmpGetAssessmentUsage);
        auto pfnSet = side.Export(120, DwmpSetAssessmentUsage);
        side.EnableEtw(true);
        DWORD dw = 0x55;
        Call(side, "get null", [&] { return pfnGet(0, nullptr); });
        Call(side, "get reserved", [&] { return pfnGet(1, &dw); });
        Fakes::Add("  out %lu", dw);
        const LSTATUS rgStatus[] = {ERROR_SUCCESS, ERROR_FILE_NOT_FOUND, ERROR_UNSUPPORTED_TYPE};
        const DWORD rgValues[] = {0, 1, 2, 3, 0xFFFFFFFF};
        for (LSTATUS statusHkcu : rgStatus)
        {
            for (LSTATUS statusHklm : rgStatus)
            {
                for (DWORD value : rgValues)
                {
                    s_statusGetHkcu = statusHkcu;
                    s_statusGetHklm = statusHklm;
                    s_dwGetHkcu = value;
                    s_dwGetHklm = value ^ 3;
                    dw = 0x55;
                    Call(side, "get", [&] { return pfnGet(0, &dw); });
                    Fakes::Add("  out %lu", dw);
                }
            }
        }
        s_statusGetHkcu = s_statusGetHklm = ERROR_SUCCESS;

        Call(side, "set reserved", [&] { return pfnSet(1, 0); });
        for (DWORD usage = 0; usage <= 4; ++usage)
            Call(side, "set", [&] { return pfnSet(0, usage); });
        Call(side, "set huge", [&] { return pfnSet(0, 0xFFFFFFFF); });
        s_statusOpen = ERROR_ACCESS_DENIED;
        Call(side, "set, create fails", [&] { return pfnSet(0, 1); });
        s_statusOpen = ERROR_SUCCESS;
        s_statusSet = ERROR_ACCESS_DENIED;
        Call(side, "set, set fails", [&] { return pfnSet(0, 2); });
        s_statusSet = ERROR_SUCCESS;
        side.EnableEtw(false);
    });
}

TEST(Diff_ColorizationRegistry)
{
    if (!ApiDiff::Load())
        return;
    RegistryFakes registry;
    // The seven values, read in the original's order, with a failure at each position (and the key's), and the
    // statuses that are expected (ERROR_FILE_NOT_FOUND) or not.
    ApiDiff::Compare("Diff_ColorizationRegistry", [](const Side &side)
    {
        auto pfn = side.Internal(0x7FF70F69934, DwmpReadColorizationParameters);
        Call(side, "null", [&] { return pfn(nullptr); });
        const LSTATUS rgStatus[] = {ERROR_FILE_NOT_FOUND, ERROR_MORE_DATA, ERROR_ACCESS_DENIED};
        for (LSTATUS status : rgStatus)
        {
            s_statusOpen = status;
            DWORD rgdw[7];
            memset(rgdw, 0x55, sizeof(rgdw));
            Call(side, "key fails", [&] { return pfn(rgdw); });
            ApiDiff::AddBytes("  params", rgdw, sizeof(rgdw));
            s_statusOpen = ERROR_SUCCESS;
            for (int iFail = -1; iFail < 7; ++iFail)
            {
                s_cQueries = 0;
                s_iQueryFail = iFail;
                s_statusQueryFail = status;
                memset(rgdw, 0x55, sizeof(rgdw));
                Call(side, "read", [&] { return pfn(rgdw); });
                ApiDiff::AddBytes("  params", rgdw, sizeof(rgdw));
            }
        }
        s_iQueryFail = -1;
        s_cQueries = 0;
    });
}

TEST(Diff_ColorizationBlend)
{
    if (!ApiDiff::Load())
        return;
    // A pure float function, compared bit for bit: colors x afterglows x the three balances over their range and past
    // it (the original converts them as unsigned).
    typedef HRESULT(__fastcall * PFN)(const DWORD *, DWORD *);
    PFN pfnOrig = OrigDwmapi::Function<PFN>(0x7FF70F69B50);
    const DWORD rgColors[] = {0x00000000, 0xFFFFFFFF, 0x6B74B8FC, 0x45409EFE, 0x80FF0000, 0x0000FF00, 0x000000FF,
                              0x12345678, 0xFFC0C0C0, 0x01010101};
    const DWORD rgBalances[] = {0, 1, 5, 8, 10, 13, 25, 33, 43, 49, 50, 51, 67, 77, 99, 100, 101, 150, 200, 1000,
                                0x7FFFFFFF, 0x80000000, 0xFFFFFFFF};
    int cCalls = 0, cDiffs = 0;
    for (DWORD color : rgColors)
    {
        for (DWORD afterglow : rgColors)
        {
            for (DWORD colorBalance : rgBalances)
            {
                for (DWORD afterglowBalance : rgBalances)
                {
                    for (DWORD blurBalance : rgBalances)
                    {
                        DWORD rgParams[7] = {color, afterglow, colorBalance, afterglowBalance, blurBalance, 0x55, 1};
                        DWORD a = 0x5555, b = 0x5555;
                        HRESULT hra = pfnOrig(rgParams, &a), hrb = DwmpCalculateColorizationColor(rgParams, &b);
                        ++cCalls;
                        if (a != b || hra != hrb)
                        {
                            if (cDiffs++ < 5)
                                printf("  blend %08lX %08lX %lu %lu %lu: orig %08lX 0x%X, ours %08lX 0x%X\n", color,
                                       afterglow, colorBalance, afterglowBalance, blurBalance, a, hra, b, hrb);
                        }
                    }
                }
            }
        }
    }
    CHECK_EQ(cDiffs, 0);
    CHECK(cCalls > 1000000);
}

TEST(Diff_IdealIconicThumbnailSize)
{
    if (!ApiDiff::Load())
        return;
    Scoped getDc("USER32.dll", "GetDC", (void *)&FakeGetDC);
    Scoped releaseDc("USER32.dll", "ReleaseDC", (void *)&FakeReleaseDC);
    Scoped caps("GDI32.dll", "GetDeviceCaps", (void *)&FakeGetDeviceCaps);
    Scoped mulDiv("KERNEL32.dll", "MulDiv", (void *)&FakeMulDiv);
    Scoped spi("USER32.dll", "SystemParametersInfoW", (void *)&FakeSystemParametersInfoW);
    // Each DPI x work areas (landscape, portrait, square, empty, inverted), and GetDC and SPI_GETWORKAREA failing.
    ApiDiff::Compare("Diff_IdealIconicThumbnailSize", [](const Side &side)
    {
        typedef BOOL(__fastcall * PFN)(SIZE *);
        PFN pfn = side.Internal(0x7FF70F6A1CC, (PFN)DwmGetIdealIconicThumbnailSize);
        auto call = [&](const char *pszWhat)
        {
            SIZE size = {0x55, 0x55};
            BOOL f = pfn(&size);
            Fakes::Add("%s -> %d %ldx%ld", pszWhat, f, size.cx, size.cy);
        };
        const int rgDpi[] = {96, 120, 144, 192, 72, 0};
        const RECT rgWork[] = {{0, 0, 1024, 738}, {0, 0, 768, 994}, {0, 0, 500, 500}, {0, 0, 0, 0},
                               {100, 100, 50, 900}, {-1920, 0, 0, 1040}, {0, 0, 3840, 2120}, {0, 0, 1, 2000}};
        for (int dpi : rgDpi)
        {
            s_dpiX = dpi;
            s_dpiY = dpi == 120 ? 96 : dpi;
            for (const RECT &rc : rgWork)
            {
                s_rcWork = rc;
                call("size");
            }
        }
        s_fWorkArea = FALSE;
        call("no work area");
        s_fWorkArea = TRUE;
        s_fGetDc = false;
        call("no DC");
        s_fGetDc = true;
        s_dpiX = s_dpiY = 96;
        s_rcWork = {0, 0, 1024, 738};
    });
}
