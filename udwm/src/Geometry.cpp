// Globals.md sections 6 and 10: geometry, region and rectangle helpers.

#include "Globals.h"
#include "D2DVector2.h"

// 0x7FF72FA1CD0 SetMargin
// Assigns the margins (each clamped to pClamp when given); returns whether anything changed.
bool SetMargin(MARGINS *pDst, int left, int right, int top, int bottom, const MARGINS *pClamp)
{
    if (pClamp)
    {
        if (left >= pClamp->cxLeftWidth)
            left = pClamp->cxLeftWidth;
        if (right >= pClamp->cxRightWidth)
            right = pClamp->cxRightWidth;
        if (top >= pClamp->cyTopHeight)
            top = pClamp->cyTopHeight;
        if (bottom >= pClamp->cyBottomHeight)
            bottom = pClamp->cyBottomHeight;
    }

    bool fChanged = false;
    if (left != pDst->cxLeftWidth)
    {
        pDst->cxLeftWidth = left;
        fChanged = true;
    }
    if (right != pDst->cxRightWidth)
    {
        pDst->cxRightWidth = right;
        fChanged = true;
    }
    if (top != pDst->cyTopHeight)
    {
        pDst->cyTopHeight = top;
        fChanged = true;
    }
    if (bottom != pDst->cyBottomHeight)
    {
        pDst->cyBottomHeight = bottom;
        fChanged = true;
    }
    return fChanged;
}

// 0x7FF72FA1F38 SetMargin
bool SetMargin(MARGINS *pDst, const MARGINS &src, const MARGINS *pClamp)
{
    return SetMargin(pDst, src.cxLeftWidth, src.cxRightWidth, src.cyTopHeight, src.cyBottomHeight, pClamp);
}

// 0x7FF72FC4328 ContainsRect
bool ContainsRect(const RECT &a, const RECT &b)
{
    return a.left <= b.left && a.right >= b.right && a.top <= b.top && a.bottom >= b.bottom;
}

// 0x7FF72FDB17C PixelAligningFactor
// v = n * scale; *pWhole = v rounded up to a whole pixel, *pFactor = the fraction that rounding adds,
// relative to v. Fractions below 1.1920929e-6 (tested in single precision) count as whole. Returns the
// pixel-aligned scale *pWhole / n.
double PixelAligningFactor(double scale, int n, double *pWhole, double *pFactor)
{
    double v = (double)n * scale;
    double frac = modf(v, pWhole);
    double delta;
    if (fabsf((float)frac) < 1.1920929e-6f)
    {
        delta = frac;
    }
    else
    {
        delta = 1.0 - frac;
        *pWhole = *pWhole + 1.0;
    }
    *pFactor = delta / v;
    return *pWhole / (double)n;
}

// 0x7FF72FD222C GetMonitorToWorldTransform
// Maps a monitor rectangle to a unit square centred on the origin, y up.
void GetMonitorToWorldTransform(D2DVector2 *pOffset, D2DVector2 *pScale, const MilPointAndSizeD *pMonitor)
{
    pOffset->x = (float)(-pMonitor->X - pMonitor->Width * 0.5);
    pOffset->y = (float)(-pMonitor->Y - pMonitor->Height * 0.5);
    pScale->x = (float)(1.0 / pMonitor->Width);
    pScale->y = (float)(-1.0 / pMonitor->Height);
}

// 0x7FF72FD22B0 IsListEmptyOrSingle
bool IsListEmptyOrSingle(const LIST_ENTRY *pList)
{
    return pList->Flink == pList || pList->Flink == pList->Blink;
}

// 0x7FF72FD4A68 GetZFromZIndexFor2DView
float GetZFromZIndexFor2DView(float z)
{
    return z / 10000.0f;
}

// MilPathGeometry serialization (WPF milcore layout) used by opcode 138.
struct MIL_PATHGEOMETRY
{
    UINT Size;
    UINT Flags;             // 0x12 = BoundsValid | IsRegionData (WPF names, guess)
    double Bounds[4];       // left, top, right, bottom
    UINT FigureCount;
    UINT Reserved;
};
static_assert(sizeof(MIL_PATHGEOMETRY) == 48, "MIL_PATHGEOMETRY");

struct MIL_PATHFIGURE
{
    UINT BackSize;          // size of the previous figure, 0 for the first
    UINT Flags;             // 0x1C = IsClosed | IsFillable | IsRectangleData (WPF names, guess)
    UINT Count;             // segments
    UINT Size;              // this figure, including its segments and points
    MilPoint2D StartPoint;
    UINT OffsetToLastSegment;
    UINT Reserved;
};
static_assert(sizeof(MIL_PATHFIGURE) == 40, "MIL_PATHFIGURE");

struct MIL_SEGMENT_POLY
{
    UINT Type;              // 5 = PolyLine
    UINT Flags;
    UINT BackSize;
    UINT Count;             // points
};
static_assert(sizeof(MIL_SEGMENT_POLY) == 16, "MIL_SEGMENT_POLY");

const UINT c_cbRegionFigure = sizeof(MIL_PATHFIGURE) + sizeof(MIL_SEGMENT_POLY) + 3 * sizeof(MilPoint2D);
static_assert(c_cbRegionFigure == 104, "region figure size");

// 0x7FF72FA90C0 UpdateGeometryFromRegionData
// Sends a region as a path geometry: one closed figure per rectangle, (L,T) as the start point followed by
// the polyline (R,T), (R,B), (L,B). EndCommand is always called once BeginCommand succeeded.
HRESULT UpdateGeometryFromRegionData(MIL_CHANNEL__ *const pChannel, const RGNDATA *pRgnData, UINT hGeometry)
{
    UINT64 cbFigures = (UINT64)c_cbRegionFigure * pRgnData->rdh.nCount;
    if (cbFigures > 0xFFFFFFFF)
    {
        MilTrace(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 41);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    UINT cbPayload = (UINT)cbFigures + sizeof(MIL_PATHGEOMETRY);
    if (cbPayload < (UINT)cbFigures)
    {
        MilTrace(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 42);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }

    MILCMD_PATHGEOMETRY cmd = { MilCmdPathGeometry, hGeometry, 0, cbPayload };
    HRESULT hr = MilChannel_BeginCommand(pChannel, &cmd, sizeof(cmd), cbPayload);
    if (FAILED(hr))
    {
        MilTrace(hr, 57);
        return hr;
    }

    MIL_PATHGEOMETRY geometry = {};
    geometry.Size = cbPayload;
    geometry.Flags = 0x12;
    geometry.Bounds[0] = (double)pRgnData->rdh.rcBound.left;
    geometry.Bounds[1] = (double)pRgnData->rdh.rcBound.top;
    geometry.Bounds[2] = (double)pRgnData->rdh.rcBound.right;
    geometry.Bounds[3] = (double)pRgnData->rdh.rcBound.bottom;
    geometry.FigureCount = pRgnData->rdh.nCount;
    hr = MilChannel_AppendCommandData(pChannel, &geometry, sizeof(geometry));
    if (FAILED(hr))
    {
        MilTrace(hr, 69);
    }
    else
    {
        const RECT *prc = (const RECT *)pRgnData->Buffer;
        UINT cbBack = 0;
        for (DWORD i = 0; i < pRgnData->rdh.nCount; ++i)
        {
            double left = prc[i].left, top = prc[i].top, right = prc[i].right, bottom = prc[i].bottom;

            MIL_PATHFIGURE figure = {};
            figure.BackSize = cbBack;
            figure.Flags = 0x1C;
            figure.Count = 1;
            figure.Size = c_cbRegionFigure;
            figure.StartPoint.X = left;
            figure.StartPoint.Y = top;
            figure.OffsetToLastSegment = sizeof(MIL_PATHFIGURE);
            hr = MilChannel_AppendCommandData(pChannel, &figure, sizeof(figure));
            if (FAILED(hr))
            {
                MilTrace(hr, 95);
                break;
            }

            MIL_SEGMENT_POLY segment = { 5, 0, 0, 3 };
            hr = MilChannel_AppendCommandData(pChannel, &segment, sizeof(segment));
            if (FAILED(hr))
            {
                MilTrace(hr, 103);
                break;
            }

            MilPoint2D points[3] = { { right, top }, { right, bottom }, { left, bottom } };
            hr = MilChannel_AppendCommandData(pChannel, points, sizeof(points));
            if (FAILED(hr))
            {
                MilTrace(hr, 107);
                break;
            }

            cbBack = c_cbRegionFigure;
        }
    }

    HRESULT hrEnd = MilChannel_EndCommand(pChannel);
    if (FAILED(hrEnd))
        MilTrace(hrEnd, 115);
    if (SUCCEEDED(hr) && FAILED(hrEnd))
        hr = hrEnd;
    return hr;
}
