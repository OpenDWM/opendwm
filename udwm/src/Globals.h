#pragma once

// docs/Globals.md: free functions and global variables.

#include "milcore.h"

struct D2DVector2;
struct D2DVector3;

extern HINSTANCE g_hInstance;

// ---- Error codes ----------------------------------------------------------------------------------------

// "A Win32/GDI call failed but GetLastError() gave no failure code" (udwm.md section 4). WGX facility; the
// symbolic name is WPF's (guess).
const HRESULT WGXERR_WIN32ERROR = (HRESULT)0x88980003;

// ---- Instrumentation (Globals.md section 4) -------------------------------------------------------------

void MilInstrumentationCheckHR(ULONG flags, const LONG *const rgIgnore, UINT cIgnore, LONG hr, UINT line);
void MilInstrumentationHandleFailure(UINT category, LONG hr, ULONG flags, UINT line);
void MilInstrumentationBreak(ULONG flags, bool unused = false);
bool IsHRInList(LONG hr, const LONG *const rg, UINT c);
bool IsOOM(LONG hr);
void DoStackCapture(UINT skip, LONG hr, UINT line);
void DoStackCapture(LONG hr, UINT line);
void EnsureStackCaptureRegisteredWithWER();
bool BreakForInstrumentation();
BOOL IsKernelDebuggerEnabled();
BOOL IsKernelDebuggerPresent();
void AssertW(const WCHAR *expr, const WCHAR *message, const WCHAR *function, const WCHAR *file, ULONG line);
HRESULT CheckGUIHandleQuota(DWORD uiFlags, HRESULT hrExceeded, HRESULT hrNotExceeded);

// The pattern used by nearly every failure site: flags 5 (break + stack capture), default ignore list. The
// line argument is the original source line, kept as a stable error id.
inline void MilTrace(HRESULT hr, UINT line)
{
    MilInstrumentationCheckHR(5, nullptr, 0, hr, line);
}

// HRESULT for a failed Win32/GDI call: the last error, or the GDI quota check when it gave no failure code.
inline HRESULT HrFromLastErrorCheckQuota()
{
    HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    if (SUCCEEDED(hr))
        hr = CheckGUIHandleQuota(GR_GDIOBJECTS, E_OUTOFMEMORY, WGXERR_WIN32ERROR);
    return hr;
}

// HRESULT for a failed Win32 call: the last error, or WGXERR_WIN32ERROR when it gave no failure code.
inline HRESULT HrFromLastError()
{
    HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    if (SUCCEEDED(hr))
        hr = WGXERR_WIN32ERROR;
    return hr;
}

// ---- Geometry and rectangle helpers (Globals.md section 6) ----------------------------------------------

struct NineGridCell { UINT x0, x1, y0, y1; };

template <typename T>
struct TypedRect_WH { T X, Y, Width, Height; };

HRESULT UpdateGeometryFromRegionData(MIL_CHANNEL__ *const pChannel, const RGNDATA *pRgnData, UINT hGeometry);

// 0x7FF72FAE190 GetNineGridRect<int,MilPointAndSizeL>
// cell = {x0, x1, y0, y1} indexes into the edge arrays.
template <typename T, typename R>
UINT GetNineGridRect(const NineGridCell &cell, const T *xs, const T *ys, R *pOut)
{
    pOut->X = xs[cell.x0];
    pOut->Width = xs[cell.x1] - xs[cell.x0];
    pOut->Y = ys[cell.y0];
    pOut->Height = ys[cell.y1] - ys[cell.y0];
    return cell.y1;
}

// 0x7FF72FC367C IntersectRectT<MilPointAndSizeL>
// Point+size intersection; an empty result is zeroed.
template <typename R>
BOOL IntersectRectT(R *pOut, const R *a, const R *b)
{
    int left = a->X > b->X ? a->X : b->X;
    int right = a->X + a->Width < b->X + b->Width ? a->X + a->Width : b->X + b->Width;
    pOut->X = left;
    pOut->Width = right - left;
    if (pOut->Width > 0)
    {
        int top = a->Y > b->Y ? a->Y : b->Y;
        int bottom = a->Y + a->Height < b->Y + b->Height ? a->Y + a->Height : b->Y + b->Height;
        pOut->Y = top;
        pOut->Height = bottom - top;
        if (pOut->Height > 0)
            return TRUE;
    }
    memset(pOut, 0, sizeof(*pOut));
    return FALSE;
}

// 0x7FF72FB3058 ClipRectAndSimilarRect<float,double>
// 0x7FF72FBE1C0 ClipRectAndSimilarRect<double,float>
// Clips r to rcClip and applies the same relative clip to s. The ratios are computed in double.
template <typename A, typename B>
void ClipRectAndSimilarRect(const RECT &rcClip, TypedRect_WH<A> &r, TypedRect_WH<B> &s)
{
    if (!(r.Width > 0) || !(r.Height > 0))
        return;

    A left = (A)rcClip.left;
    if (left <= r.X)
        left = r.X;
    A top = (A)rcClip.top;
    if (top <= r.Y)
        top = r.Y;
    A right = (A)rcClip.right;
    if (r.X + r.Width <= right)
        right = r.X + r.Width;
    A bottom = (A)rcClip.bottom;
    if (r.Y + r.Height <= bottom)
        bottom = r.Y + r.Height;

    TypedRect_WH<A> clipped = { left, top, (A)(right - left), (A)(bottom - top) };
    A dx = left - r.X;
    A dy = top - r.Y;

    s.X = (B)((double)dx * (double)s.Width / (double)r.Width + (double)s.X);
    s.Y = (B)((double)dy * (double)s.Height / (double)r.Height + (double)s.Y);
    s.Width = (B)((double)clipped.Width * (double)s.Width / (double)r.Width);
    s.Height = (B)((double)clipped.Height * (double)s.Height / (double)r.Height);
    r = clipped;
}

bool ContainsRect(const RECT &a, const RECT &b);
double PixelAligningFactor(double scale, int n, double *pWhole, double *pFactor);
void GetMonitorToWorldTransform(D2DVector2 *pOffset, D2DVector2 *pScale, const MilPointAndSizeD *pMonitor);
bool IsListEmptyOrSingle(const LIST_ENTRY *pList);
float GetZFromZIndexFor2DView(float z);
bool SetMargin(MARGINS *pDst, int left, int right, int top, int bottom, const MARGINS *pClamp);
bool SetMargin(MARGINS *pDst, const MARGINS &src, const MARGINS *pClamp);

// ---- Colour (Globals.md section 7) ----------------------------------------------------------------------

extern const float GammaLUT_sRGB_to_scRGB[256];

void Premultiply(D3DCOLORVALUE *pColor);
void Unpremultiply(D3DCOLORVALUE *pColor);
void PacksRGBColor(const float rgba[4], BYTE bgra[4]);
void NormalizesRGBColor(const BYTE bgra[4], float rgba[4]);
void sRGBColorToscRGBColor(const float src[4], float dst[4]);
HRESULT DwmpReadColorizationParameters(DWORD params[7]);
HRESULT DwmpLoadColorizationParameter(HKEY hKey, const WCHAR *name, DWORD *pValue);
HRESULT DwmpSaveColorizationParameter(HKEY hKey, const WCHAR *name, DWORD value);
HRESULT DwmpPersistColorizationParameters(const DWORD params[7]);
HRESULT DwmpCalculateColorizationColor(const DWORD params[7], DWORD *pColor);

// ---- Registry and system settings (Globals.md sections 9 and 10) ----------------------------------------

LSTATUS DwmRegGetDword(HKEY hKey, const WCHAR *subKey, const WCHAR *value, DWORD *pData);
LSTATUS DwmRegGetPreferenceDword(const WCHAR *value, DWORD *pData);
LSTATUS DwmRegGetPolicyDword(const WCHAR *value, DWORD *pData);
LSTATUS DwmRegSetDword(HKEY hKey, const WCHAR *subKey, const WCHAR *value, DWORD data);
bool RegGetDword(HKEY hKey, const WCHAR *const value, DWORD *pData);
bool RegGetHKLMDword(const WCHAR *const subKey, const WCHAR *const value, DWORD *pData);
bool ConvertHexStringToInt(const WCHAR *psz, int *pValue);
bool IsBiDiLocalizedSystemEx(LANGID *pLangId);
DWORD DwmGetPriorityClass();
BOOL DwmGetIdealIconicThumbnailSize(SIZE *pSize);
bool WinSqmIsOptedIn_CachedInDwm();
bool SLGetHelper(const WCHAR *name);
DWORD GetWindowThemeAttributes(HWND const hwnd);
HWND GetWindowMDIOwner(HWND const hwnd);
HRESULT HideWindow(class CWindowData *pWindowData);
void RestoreWindow(class CWindowData *pWindowData);

// user32's private GetWindowRgnEx (src/import/user32private.def): the window's region in window coordinates
// (flags 1: a right-to-left window's not mirrored; win32kfull 0x1C01F9520 on 19041). ERROR when it has none.
extern "C" int WINAPI GetWindowRgnEx(HWND hwnd, HRGN hrgn, UINT flags);
