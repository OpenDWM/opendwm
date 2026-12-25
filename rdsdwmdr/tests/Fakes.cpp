// The remote display device's fakes and the trace (Fakes.h).

#include "Fakes.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "OrigRdsdwmdr.h"
#include "Test.h"
#include "platform/Platform.h"

namespace
{
    const size_t c_cchTrace = 256 * 1024;
    char s_szTrace[c_cchTrace];
    char s_szFirst[c_cchTrace];
    size_t s_cchTrace;

    Fakes::Script s_script;
    CRITICAL_SECTION s_cs;
    INIT_ONCE s_initOnce = INIT_ONCE_STATIC_INIT;

    BOOL CALLBACK InitLock(PINIT_ONCE, PVOID, PVOID *)
    {
        InitializeCriticalSection(&s_cs);
        return TRUE;
    }

    // The fakes' handles: recognizable values no real handle has.
    HDC const c_hdcDisplay = reinterpret_cast<HDC>(0x0DC00001);     // gdi32 #2000's
    HDC const c_hdcDevice = reinterpret_cast<HDC>(0x0DC00002);      // CreateDCW's
    HGDIOBJ const c_hPrevious = reinterpret_cast<HGDIOBJ>(0x0B0B0001);
    HKEY const c_hkeyWinStations = reinterpret_cast<HKEY>(0x4E600001);
    HDESK const c_hdeskInput = reinterpret_cast<HDESK>(0x0DE50001);  // OpenInputDesktop's
    HDESK const c_hdeskOwn = reinterpret_cast<HDESK>(0x0DE50002);    // GetThreadDesktop's: "Default"

    // This machine's functions, read before anything is patched.
    struct Real
    {
        decltype(&::CreateCompatibleDC) CreateCompatibleDC;
        decltype(&::CreateDIBSection) CreateDIBSection;
        decltype(&::SelectObject) SelectObject;
        decltype(&::SelectClipRgn) SelectClipRgn;
        decltype(&::BitBlt) BitBlt;
        decltype(&::DeleteDC) DeleteDC;
        decltype(&::Polyline) Polyline;
        decltype(&::MoveToEx) MoveToEx;
        decltype(&::LineTo) LineTo;
        decltype(&::GetRgnBox) GetRgnBox;
        decltype(&::GetObjectW) GetObjectW;
        decltype(&::RegOpenKeyExW) RegOpenKeyExW;
        decltype(&::RegQueryValueExW) RegQueryValueExW;
        decltype(&::RegCloseKey) RegCloseKey;
    } s_real;

    template <typename T>
    void ReadReal(T &pfn, const char *pszDll, const char *pszName)
    {
        pfn = reinterpret_cast<T>(GetProcAddress(GetModuleHandleA(pszDll), pszName));
    }

    // The memory DCs CreateCompatibleDC made, so that the trace can name them.
    HDC s_rghdcMem[32];

    const char *DcLabel(HDC hdc)
    {
        if (hdc == c_hdcDisplay)
            return "display";
        if (hdc == c_hdcDevice)
            return "device";
        if (!hdc)
            return "null";
        for (HDC hdcMem : s_rghdcMem)
        {
            if (hdcMem == hdc)
                return "mem";
        }
        return "?";
    }

    bool IsFakeDc(HDC hdc)
    {
        return hdc == c_hdcDisplay || hdc == c_hdcDevice;
    }

    void RegionText(HRGN hrgn, char *psz, size_t cch)
    {
        if (!hrgn)
        {
            strcpy_s(psz, cch, "null");
            return;
        }
        RECT rc = {};
        int iKind = s_real.GetRgnBox(hrgn, &rc);
        DWORD cRects = 0;
        if (DWORD cb = GetRegionData(hrgn, 0, nullptr))
        {
            RGNDATA *pData = static_cast<RGNDATA *>(malloc(cb));
            if (pData && GetRegionData(hrgn, cb, pData))
                cRects = pData->rdh.nCount;
            free(pData);
        }
        sprintf_s(psz, cch, "rgn(%ld,%ld,%ld,%ld; %lu rects, kind %d)", rc.left, rc.top, rc.right, rc.bottom, cRects,
                  iKind);
    }

    // ---- the fakes ---------------------------------------------------------------------------------------------

    HDC WINAPI FakeCreateDCW(LPCWSTR pszDriver, LPCWSTR pszDevice, LPCWSTR, const DEVMODEW *)
    {
        Fakes::Add("CreateDCW(%ls, %ls)", pszDriver ? pszDriver : L"null", pszDevice ? pszDevice : L"null");
        if (s_script.fFailDisplayDC)
        {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return nullptr;
        }
        return c_hdcDevice;
    }

    // Windows 7's display DC (Platform::CreateRemoteDisplayDC); 10240's DLL never makes one.
    HDC WINAPI FakeCreateICW(LPCWSTR pszDriver, LPCWSTR pszDevice, LPCWSTR, const DEVMODEW *)
    {
        Fakes::Add("CreateICW(%ls, %ls)", pszDriver ? pszDriver : L"null", pszDevice ? pszDevice : L"null");
        if (s_script.fFailDisplayDC)
        {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return nullptr;
        }
        return c_hdcDevice;
    }

    HDC WINAPI FakeCreateDCExW(LPCWSTR pszDriver, LPCWSTR pszDevice, LPCWSTR, const DEVMODEW *, DWORD dwFlags)
    {
        Fakes::Add("CreateDCExW(%ls, %ls, %lu)", pszDriver ? pszDriver : L"null", pszDevice ? pszDevice : L"null",
                   dwFlags);
        if (s_script.fFailDisplayDC)
        {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return nullptr;
        }
        return c_hdcDisplay;
    }

    BOOL WINAPI FakeDwmCreatedBitmapRemotingOutput()
    {
        Fakes::Add("DwmCreatedBitmapRemotingOutput");
        return TRUE;
    }

    int WINAPI FakeExtEscape(HDC hdc, int iEscape, int cbIn, LPCSTR pvIn, int cbOut, LPSTR pvOut)
    {
        char szHex[256] = {};
        for (int i = 0; i < cbIn && i < 64; ++i)
            sprintf_s(szHex + strlen(szHex), sizeof(szHex) - strlen(szHex), "%s%02X", i && i % 4 == 0 ? " " : "",
                      static_cast<BYTE>(pvIn[i]));
        Fakes::Add("ExtEscape(%s, 0x%X, %d, %s, %d, %p)", DcLabel(hdc), iEscape, cbIn, szHex, cbOut, pvOut);
        int i = s_script.cEscapes++;
        int iResult = i < s_script.cScriptedEscapes ? s_script.rgiEscapeResults[i] : 1;
        if (iResult < 0)
            SetLastError(ERROR_GEN_FAILURE);
        return iResult;
    }

    BOOL WINAPI FakeDeleteDC(HDC hdc)
    {
        if (IsFakeDc(hdc))
        {
            Fakes::Add("DeleteDC(%s)", DcLabel(hdc));
            return TRUE;
        }
        for (HDC &hdcMem : s_rghdcMem)
        {
            if (hdcMem == hdc)
                hdcMem = nullptr;
        }
        return s_real.DeleteDC(hdc);
    }

    HDC WINAPI FakeCreateCompatibleDC(HDC hdc)
    {
        HDC hdcNew = s_real.CreateCompatibleDC(hdc);
        Fakes::Add("CreateCompatibleDC(%s) -> %s", DcLabel(hdc), hdcNew ? "ok" : "null");
        for (HDC &hdcMem : s_rghdcMem)
        {
            if (!hdcMem)
            {
                hdcMem = hdcNew;
                break;
            }
        }
        return hdcNew;
    }

    HBITMAP WINAPI FakeCreateDIBSection(HDC hdc, const BITMAPINFO *pbmi, UINT usage, void **ppvBits, HANDLE hSection,
                                        DWORD dwOffset)
    {
        const BITMAPINFOHEADER &h = pbmi->bmiHeader;
        Fakes::Add("CreateDIBSection(%s, size %lu, %ld x %ld, %u planes, %u bpp, compression %lu, image %lu, usage %u, "
                   "section %s, offset %lu)",
                   DcLabel(hdc), h.biSize, h.biWidth, h.biHeight, h.biPlanes, h.biBitCount, h.biCompression,
                   h.biSizeImage, usage, hSection ? "yes" : "null", dwOffset);
        return s_real.CreateDIBSection(hdc, pbmi, usage, ppvBits, hSection, dwOffset);
    }

    HGDIOBJ WINAPI FakeSelectObject(HDC hdc, HGDIOBJ h)
    {
        if (!IsFakeDc(hdc))
            return s_real.SelectObject(hdc, h);
        LOGPEN pen = {};
        if (h == c_hPrevious)
            Fakes::Add("SelectObject(%s, previous)", DcLabel(hdc));
        else if (s_real.GetObjectW(h, sizeof(pen), &pen) == sizeof(pen))
            Fakes::Add("SelectObject(%s, pen(style %u, width %ld, color %06lX))", DcLabel(hdc), pen.lopnStyle,
                       pen.lopnWidth.x, pen.lopnColor);
        else
            Fakes::Add("SelectObject(%s, ?)", DcLabel(hdc));
        return c_hPrevious;
    }

    int WINAPI FakeSelectClipRgn(HDC hdc, HRGN hrgn)
    {
        if (!IsFakeDc(hdc))
            return s_real.SelectClipRgn(hdc, hrgn);
        char sz[128];
        RegionText(hrgn, sz, sizeof(sz));
        Fakes::Add("SelectClipRgn(%s, %s)", DcLabel(hdc), sz);
        return SIMPLEREGION;
    }

    BOOL WINAPI FakeBitBlt(HDC hdc, int x, int y, int cx, int cy, HDC hdcSrc, int x1, int y1, DWORD rop)
    {
        if (!IsFakeDc(hdc))
            return s_real.BitBlt(hdc, x, y, cx, cy, hdcSrc, x1, y1, rop);
        Fakes::Add("BitBlt(%s, %d, %d, %d, %d, %s, %d, %d, 0x%lX)", DcLabel(hdc), x, y, cx, cy, DcLabel(hdcSrc), x1, y1,
                   rop);
        return TRUE;
    }

    BOOL WINAPI FakePolyline(HDC hdc, const POINT *ppt, int cpt)
    {
        if (!IsFakeDc(hdc))
            return s_real.Polyline(hdc, ppt, cpt);
        char sz[256] = {};
        for (int i = 0; i < cpt && i < 8; ++i)
            sprintf_s(sz + strlen(sz), sizeof(sz) - strlen(sz), " (%ld,%ld)", ppt[i].x, ppt[i].y);
        Fakes::Add("Polyline(%s,%s)", DcLabel(hdc), sz);
        return TRUE;
    }

    BOOL WINAPI FakeMoveToEx(HDC hdc, int x, int y, LPPOINT ppt)
    {
        if (!IsFakeDc(hdc))
            return s_real.MoveToEx(hdc, x, y, ppt);
        Fakes::Add("MoveToEx(%s, %d, %d)", DcLabel(hdc), x, y);
        return TRUE;
    }

    BOOL WINAPI FakeLineTo(HDC hdc, int x, int y)
    {
        if (!IsFakeDc(hdc))
            return s_real.LineTo(hdc, x, y);
        Fakes::Add("LineTo(%s, %d, %d)", DcLabel(hdc), x, y);
        return TRUE;
    }

    BOOL WINAPI FakeEnumDisplayDevicesW(LPCWSTR pszDevice, DWORD iDevNum, PDISPLAY_DEVICEW pDevice, DWORD)
    {
        if (pszDevice || iDevNum > 1)
            return FALSE;
        DWORD cb = pDevice->cb;
        ZeroMemory(pDevice, cb);
        pDevice->cb = cb;
        if (iDevNum == 0)
        {
            wcscpy_s(pDevice->DeviceName, L"\\\\.\\DISPLAY1");
            wcscpy_s(pDevice->DeviceString, s_script.pszDeviceString);
            pDevice->StateFlags = DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | DISPLAY_DEVICE_PRIMARY_DEVICE | 0x04000000;
        }
        else
        {
            wcscpy_s(pDevice->DeviceName, L"\\\\.\\DISPLAY2");
            wcscpy_s(pDevice->DeviceString, L"Some GPU");
        }
        return TRUE;
    }

    LSTATUS WINAPI FakeRegOpenKeyExW(HKEY hKey, LPCWSTR pszSubKey, DWORD dwOptions, REGSAM sam, PHKEY phkResult)
    {
        if (hKey == HKEY_LOCAL_MACHINE && pszSubKey && wcsstr(pszSubKey, L"Terminal Server\\WinStations"))
        {
            Fakes::Add("RegOpenKeyExW(HKLM\\%ls, %lu, 0x%lX)", pszSubKey, dwOptions, sam);
            *phkResult = c_hkeyWinStations;
            return ERROR_SUCCESS;
        }
        return s_real.RegOpenKeyExW(hKey, pszSubKey, dwOptions, sam, phkResult);
    }

    LSTATUS WINAPI FakeRegQueryValueExW(HKEY hKey, LPCWSTR pszValue, LPDWORD pdwReserved, LPDWORD pdwType, LPBYTE pbData,
                                        LPDWORD pcbData)
    {
        if (hKey != c_hkeyWinStations)
            return s_real.RegQueryValueExW(hKey, pszValue, pdwReserved, pdwType, pbData, pcbData);
        Fakes::Add("RegQueryValueExW(%ls, %lu bytes)", pszValue, pcbData ? *pcbData : 0);
        const DWORD *pdw = nullptr;
        if (_wcsicmp(pszValue, L"DWMFRAMEINTERVAL") == 0 && s_script.fFrameInterval)
            pdw = &s_script.dwFrameInterval;
        else if (_wcsicmp(pszValue, L"DwmDirectRenderingFlags") == 0 && s_script.fRenderingFlags)
            pdw = &s_script.dwRenderingFlags;
        if (!pdw)
            return ERROR_FILE_NOT_FOUND;
        if (pdwType)
            *pdwType = REG_DWORD;
        if (pbData && pcbData && *pcbData >= sizeof(DWORD))
            memcpy(pbData, pdw, sizeof(DWORD));
        if (pcbData)
            *pcbData = sizeof(DWORD);
        return ERROR_SUCCESS;
    }

    LSTATUS WINAPI FakeRegCloseKey(HKEY hKey)
    {
        return hKey == c_hkeyWinStations ? ERROR_SUCCESS : s_real.RegCloseKey(hKey);
    }

    // The desktops, for Windows 7's Platform::ShowsComposedDesktop: the input desktop is the script's, the thread's is
    // "Default".
    HDESK WINAPI FakeOpenInputDesktop(DWORD, BOOL, ACCESS_MASK)
    {
        if (!s_script.pszInputDesktop)
        {
            SetLastError(ERROR_ACCESS_DENIED);
            return nullptr;
        }
        return c_hdeskInput;
    }

    HDESK WINAPI FakeGetThreadDesktop(DWORD)
    {
        return c_hdeskOwn;
    }

    BOOL WINAPI FakeGetUserObjectInformationW(HANDLE hObj, int nIndex, PVOID pvInfo, DWORD cbInfo, LPDWORD pcbNeeded)
    {
        const wchar_t *pszName = hObj == c_hdeskInput ? s_script.pszInputDesktop
                                 : hObj == c_hdeskOwn ? L"Default"
                                                      : nullptr;
        if (!pszName || nIndex != UOI_NAME)
        {
            SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
        DWORD cb = static_cast<DWORD>((wcslen(pszName) + 1) * sizeof(wchar_t));
        if (pcbNeeded)
            *pcbNeeded = cb;
        if (cbInfo < cb)
        {
            SetLastError(ERROR_INSUFFICIENT_BUFFER);
            return FALSE;
        }
        memcpy(pvInfo, pszName, cb);
        return TRUE;
    }

    BOOL WINAPI FakeCloseDesktop(HDESK hDesktop)
    {
        return hDesktop == c_hdeskInput;
    }

    // The original's import name (nullptr: only ours imports it), this executable's (gdi32's ordinals are the platform
    // layer's slots, by meaning).
    struct Fake
    {
        const char *pszOrig;
        const char *pszOwn;
        void *pfn;
    };
    const Fake c_rgFakes[] = {
        {"CreateDCW", "CreateDCW", (void *)&FakeCreateDCW},
        {nullptr, "CreateICW", (void *)&FakeCreateICW},
        {"#2000", "CreateDCExW", (void *)&FakeCreateDCExW},
        {"#1014", "DwmCreatedBitmapRemotingOutput", (void *)&FakeDwmCreatedBitmapRemotingOutput},
        {"ExtEscape", "ExtEscape", (void *)&FakeExtEscape},
        {"DeleteDC", "DeleteDC", (void *)&FakeDeleteDC},
        {"CreateCompatibleDC", "CreateCompatibleDC", (void *)&FakeCreateCompatibleDC},
        {"CreateDIBSection", "CreateDIBSection", (void *)&FakeCreateDIBSection},
        {"SelectObject", "SelectObject", (void *)&FakeSelectObject},
        {"SelectClipRgn", "SelectClipRgn", (void *)&FakeSelectClipRgn},
        {"BitBlt", "BitBlt", (void *)&FakeBitBlt},
        {"Polyline", "Polyline", (void *)&FakePolyline},
        {"MoveToEx", "MoveToEx", (void *)&FakeMoveToEx},
        {"LineTo", "LineTo", (void *)&FakeLineTo},
        {"EnumDisplayDevicesW", "EnumDisplayDevicesW", (void *)&FakeEnumDisplayDevicesW},
        {"RegOpenKeyExW", "RegOpenKeyExW", (void *)&FakeRegOpenKeyExW},
        {"RegQueryValueExW", "RegQueryValueExW", (void *)&FakeRegQueryValueExW},
        {"RegCloseKey", "RegCloseKey", (void *)&FakeRegCloseKey},
        {nullptr, "OpenInputDesktop", (void *)&FakeOpenInputDesktop},
        {nullptr, "GetThreadDesktop", (void *)&FakeGetThreadDesktop},
        {nullptr, "GetUserObjectInformationW", (void *)&FakeGetUserObjectInformationW},
        {nullptr, "CloseDesktop", (void *)&FakeCloseDesktop},
    };

    // ---- this executable's import slots ------------------------------------------------------------------------

    void PatchSlot(void **ppSlot, void *pfn)
    {
        DWORD dwOld;
        VirtualProtect(ppSlot, sizeof(*ppSlot), PAGE_READWRITE, &dwOld);
        *ppSlot = pfn;
        VirtualProtect(ppSlot, sizeof(*ppSlot), dwOld, &dwOld);
    }

    bool SetOwnImport(const char *pszName, void *pfn)
    {
        BYTE *pBase = reinterpret_cast<BYTE *>(GetModuleHandleW(nullptr));
        IMAGE_NT_HEADERS *pNt =
            reinterpret_cast<IMAGE_NT_HEADERS *>(pBase + reinterpret_cast<IMAGE_DOS_HEADER *>(pBase)->e_lfanew);
        const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        bool fFound = false;
        for (IMAGE_IMPORT_DESCRIPTOR *pImport = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(pBase + dir.VirtualAddress);
             pImport->Name; ++pImport)
        {
            ULONG_PTR *pName = reinterpret_cast<ULONG_PTR *>(pBase + pImport->OriginalFirstThunk);
            void **ppSlot = reinterpret_cast<void **>(pBase + pImport->FirstThunk);
            for (; *pName; ++pName, ++ppSlot)
            {
                if (!(*pName & IMAGE_ORDINAL_FLAG64) &&
                    strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(pBase + *pName)->Name, pszName) == 0)
                {
                    PatchSlot(ppSlot, pfn);
                    fFound = true;
                }
            }
        }
        if (fFound)
            return true;
        // gdi32's ordinals: the platform layer's slots, on the builds they are for.
        if (void **ppSlot = Platform::SlotForTests(pszName))
        {
            *ppSlot = pfn;
            return true;
        }
        return false;
    }
}

void Fakes::Reset()
{
    InitOnceExecuteOnce(&s_initOnce, InitLock, nullptr, nullptr);
    EnterCriticalSection(&s_cs);
    s_cchTrace = 0;
    s_szTrace[0] = 0;
    LeaveCriticalSection(&s_cs);
}

void Fakes::Add(const char *pszFormat, ...)
{
    InitOnceExecuteOnce(&s_initOnce, InitLock, nullptr, nullptr);
    EnterCriticalSection(&s_cs);
    va_list args;
    va_start(args, pszFormat);
    int cch = vsnprintf(s_szTrace + s_cchTrace, c_cchTrace - s_cchTrace - 2, pszFormat, args);
    va_end(args);
    if (cch > 0)
    {
        s_cchTrace = strlen(s_szTrace);
        s_szTrace[s_cchTrace++] = '\n';
        s_szTrace[s_cchTrace] = 0;
    }
    LeaveCriticalSection(&s_cs);
}

const char *Fakes::Text()
{
    return s_szTrace;
}

Fakes::Script &Fakes::GetScript()
{
    return s_script;
}

void Fakes::ResetScript()
{
    ZeroMemory(&s_script, sizeof(s_script));
    s_script.pszDeviceString = L"RDPUDD Chained DD";
    s_script.pszInputDesktop = L"Default";
}

void Fakes::Install()
{
    static bool s_fRealRead;
    if (!s_fRealRead)
    {
        ReadReal(s_real.CreateCompatibleDC, "gdi32.dll", "CreateCompatibleDC");
        ReadReal(s_real.CreateDIBSection, "gdi32.dll", "CreateDIBSection");
        ReadReal(s_real.SelectObject, "gdi32.dll", "SelectObject");
        ReadReal(s_real.SelectClipRgn, "gdi32.dll", "SelectClipRgn");
        ReadReal(s_real.BitBlt, "gdi32.dll", "BitBlt");
        ReadReal(s_real.DeleteDC, "gdi32.dll", "DeleteDC");
        ReadReal(s_real.Polyline, "gdi32.dll", "Polyline");
        ReadReal(s_real.MoveToEx, "gdi32.dll", "MoveToEx");
        ReadReal(s_real.LineTo, "gdi32.dll", "LineTo");
        ReadReal(s_real.GetRgnBox, "gdi32.dll", "GetRgnBox");
        ReadReal(s_real.GetObjectW, "gdi32.dll", "GetObjectW");
        ReadReal(s_real.RegOpenKeyExW, "advapi32.dll", "RegOpenKeyExW");
        ReadReal(s_real.RegQueryValueExW, "advapi32.dll", "RegQueryValueExW");
        ReadReal(s_real.RegCloseKey, "advapi32.dll", "RegCloseKey");
        s_fRealRead = true;
        ResetScript();
    }
    for (const Fake &fake : c_rgFakes)
    {
        if (fake.pszOrig && !OrigRdsdwmdr::SetImport(fake.pszOrig, fake.pfn))
        {
            printf("  the original has no import %s\n", fake.pszOrig);
            ++g_cFailures;
        }
        // Windows 7's path has no use for gdi32's ordinals: no slot then.
        if (!SetOwnImport(fake.pszOwn, fake.pfn) && (!fake.pszOrig || fake.pszOrig[0] != '#'))
        {
            printf("  this executable has no import %s\n", fake.pszOwn);
            ++g_cFailures;
        }
    }
}

bool Fakes::SameTrace(const char *pszTest, void (*fnOrig)(void *), void (*fnOurs)(void *), void *pv)
{
    Script script = s_script;
    Reset();
    fnOrig(pv);
    strcpy_s(s_szFirst, s_szTrace);
    s_script = script;
    Reset();
    fnOurs(pv);
    // RDSDWMDR_TRACE=1 prints each compared trace, to see what a test covers.
    char szTrace[4];
    if (GetEnvironmentVariableA("RDSDWMDR_TRACE", szTrace, sizeof(szTrace)))
        printf("---- %s\n%s", pszTest, s_szTrace);
    if (strcmp(s_szFirst, s_szTrace) == 0)
        return true;

    size_t i = 0;
    while (s_szFirst[i] && s_szFirst[i] == s_szTrace[i])
        ++i;
    while (i && s_szFirst[i - 1] != '\n')
        --i;
    printf("  FAILED %s: traces differ at:\n    orig: %.300s\n    ours: %.300s\n", pszTest, s_szFirst + i,
           s_szTrace + i);
    ++g_cFailures;
    return false;
}
