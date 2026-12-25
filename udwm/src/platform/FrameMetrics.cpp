// PORT10: the frame's metrics for a DPI (FrameMetrics.h).

#include "platform/FrameMetrics.h"
#include "platform/Platform.h"

#include "CDesktopManager.h"

typedef int(WINAPI *PFN_GetSystemMetricsForDpi)(int index, UINT dpi);
typedef BOOL(WINAPI *PFN_SystemParametersInfoForDpi)(UINT action, UINT param, void *pv, UINT flags, UINT dpi);
typedef BOOL(WINAPI *PFN_AdjustWindowRectExForDpi)(RECT *prc, DWORD style, BOOL fMenu, DWORD exStyle, UINT dpi);
typedef BOOL(WINAPI *PFN_GetDpiForMonitorInternal)(HMONITOR hMonitor, int type, UINT *pdpiX, UINT *pdpiY);

namespace
{
struct Entry
{
    UINT dpi;                   // 0: free
    int iGlyphSet;
    NONCLIENTMETRICSW metrics;
};
Entry s_rgEntries[8];           // more scales than that at once: the oldest goes
UINT s_iNextEntry;
int s_iGlyphSetSession;
UINT s_dpiSystem;

UINT SystemDpi()
{
    if (!s_dpiSystem)
    {
        HDC hdc = GetDC(nullptr);
        int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 0;
        if (hdc)
            ReleaseDC(nullptr, hdc);
        s_dpiSystem = dpi > 0 ? dpi : 96;
    }
    return s_dpiSystem;
}

int Scale(int value, UINT dpi)
{
    return MulDiv(value, dpi, SystemDpi());
}

Entry &Find(UINT dpi)
{
    for (Entry &entry : s_rgEntries)
    {
        if (entry.dpi == dpi)
            return entry;
    }
    Entry &entry = s_rgEntries[s_iNextEntry];
    s_iNextEntry = (s_iNextEntry + 1) % ARRAYSIZE(s_rgEntries);
    entry.dpi = dpi;
    entry.iGlyphSet = -1;

    PFN_SystemParametersInfoForDpi pfn = PLATFORM_CALL(SystemParametersInfoForDpi, PFN_SystemParametersInfoForDpi);
    entry.metrics.cbSize = sizeof(entry.metrics);
    if (!pfn || !pfn(SPI_GETNONCLIENTMETRICS, sizeof(entry.metrics), &entry.metrics, 0, dpi))
    {
        entry.metrics = CDesktopManager::s_pDesktopManagerInstance->m_nonClientMetrics;
        entry.metrics.iCaptionHeight = Scale(entry.metrics.iCaptionHeight, dpi);
        entry.metrics.iSmCaptionHeight = Scale(entry.metrics.iSmCaptionHeight, dpi);
        entry.metrics.lfCaptionFont.lfHeight = Scale(entry.metrics.lfCaptionFont.lfHeight, dpi);
    }
    return entry;
}
}

const NONCLIENTMETRICSW &FrameMetrics::NonClient(UINT dpi)
{
    return dpi ? Find(dpi).metrics : CDesktopManager::s_pDesktopManagerInstance->m_nonClientMetrics;
}

int FrameMetrics::SystemMetric(int index, UINT dpi)
{
    if (!dpi)
        return GetSystemMetrics(index);
    PFN_GetSystemMetricsForDpi pfn = PLATFORM_CALL(GetSystemMetricsForDpi, PFN_GetSystemMetricsForDpi);
    if (pfn)
        return pfn(index, dpi);
    int value = GetSystemMetrics(index);
    // Of those the frame uses, the ones that grow with the DPI (win32k's IsDpiDependentMetric).
    return index == SM_CYSIZE || index == SM_CXSMICON || index == SM_CYSMICON ? Scale(value, dpi) : value;
}

void FrameMetrics::AdjustWindowRect(RECT *prc, DWORD dwStyle, DWORD dwExStyle, UINT dpi)
{
    if (dpi)
    {
        PFN_AdjustWindowRectExForDpi pfn = PLATFORM_CALL(AdjustWindowRectExForDpi, PFN_AdjustWindowRectExForDpi);
        if (pfn)
        {
            pfn(prc, dwStyle, FALSE, dwExStyle, dpi);
            return;
        }
        RECT rc = {};
        AdjustWindowRectEx(&rc, dwStyle, FALSE, dwExStyle);
        prc->left += Scale(rc.left, dpi);
        prc->top += Scale(rc.top, dpi);
        prc->right += Scale(rc.right, dpi);
        prc->bottom += Scale(rc.bottom, dpi);
        return;
    }
    AdjustWindowRectEx(prc, dwStyle, FALSE, dwExStyle);
}

double FrameMetrics::MonitorScale(HMONITOR hMonitor)
{
    PFN_GetDpiForMonitorInternal pfn = PLATFORM_CALL(GetDpiForMonitorInternal, PFN_GetDpiForMonitorInternal);
    UINT dpiX = 0, dpiY = 0;
    if (pfn && hMonitor && pfn(hMonitor, 0 /* MDT_EFFECTIVE_DPI */, &dpiX, &dpiY) && dpiX)
        return dpiX / 96.0;
    return CDesktopManager::s_pDesktopManagerInstance->m_dpiScaleX;
}

int &FrameMetrics::GlyphSet(UINT dpi)
{
    return dpi ? Find(dpi).iGlyphSet : s_iGlyphSetSession;
}

void FrameMetrics::Reset()
{
    for (Entry &entry : s_rgEntries)
        entry.dpi = 0;
    s_iNextEntry = 0;
    s_iGlyphSetSession = -1;
    s_dpiSystem = 0;
}
