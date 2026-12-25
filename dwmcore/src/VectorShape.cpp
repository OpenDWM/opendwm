// docs/VectorShape.md (OpenDWM)

#include "VectorShape.h"
#include "CMILMatrix.h"
#include "ClipTransform.h"
#include "CSystemMemoryBitmap.h"
#include "IFigureData.h"
#include "Instrumentation.h"
#include "WPF.h"
#include "platform/Platform.h"

#include <d2d1.h>
#include <math.h>
#include <string.h>

namespace
{
const float c_rArcToBezier = 0.5522847498f;     // a quarter circle's control points, per radius
const UINT c_cBezierSteps = 64;                 // the chords a Bezier's length is measured by

ID2D1Factory *GetFactory()
{
    static ID2D1Factory *s_pFactory;            // for the process
    if (!s_pFactory)
    {
        typedef HRESULT(WINAPI * PFN)(D2D1_FACTORY_TYPE, REFIID, const D2D1_FACTORY_OPTIONS *, void **);
        PFN pfn = PLATFORM_CALL(D2D1CreateFactory, PFN);
        ID2D1Factory *pFactory = nullptr;
        if (pfn && SUCCEEDED(pfn(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory), nullptr,
                                 reinterpret_cast<void **>(&pFactory))) &&
            InterlockedCompareExchangePointer(reinterpret_cast<void **>(&s_pFactory), pFactory, nullptr))
        {
            pFactory->Release();
        }
    }
    return s_pFactory;
}

MilPoint2F ToPoint(const D2D1_POINT_2F &pt)
{
    return {pt.x, pt.y};
}

D2D1_POINT_2F ToPoint(const MilPoint2F &pt)
{
    return {pt.X, pt.Y};
}

MilPoint2F Lerp(const MilPoint2F &a, const MilPoint2F &b, float t)
{
    return {a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t};
}

float Distance(const MilPoint2F &a, const MilPoint2F &b)
{
    return sqrtf((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y));
}

MilPoint2F BezierPoint(const MilPoint2F (&p)[4], float t)
{
    const float s = 1.0f - t;
    const float a = s * s * s, b = 3.0f * s * s * t, c = 3.0f * s * t * t, d = t * t * t;
    return {a * p[0].X + b * p[1].X + c * p[2].X + d * p[3].X, a * p[0].Y + b * p[1].Y + c * p[2].Y + d * p[3].Y};
}

// How many chords, at even parameters, stay within a sixteenth of a unit of the curve (Wang's bound).
UINT GetChordCount(const MilPoint2F (&q)[4])
{
    const float ax = fabsf(q[0].X - 2.0f * q[1].X + q[2].X), bx = fabsf(q[1].X - 2.0f * q[2].X + q[3].X);
    const float ay = fabsf(q[0].Y - 2.0f * q[1].Y + q[2].Y), by = fabsf(q[1].Y - 2.0f * q[2].Y + q[3].Y);
    const float dx = ax > bx ? ax : bx, dy = ay > by ? ay : by;
    const float rSteps = sqrtf(12.0f * sqrtf(dx * dx + dy * dy));
    return rSteps > 1.0f ? (rSteps < 500.0f ? static_cast<UINT>(ceilf(rSteps)) : 500) : 1;
}

// Direct2D's figures into a CShape. On the stack: its references are not counted.
class CShapeSink : public ID2D1SimplifiedGeometrySink
{
public:
    explicit CShapeSink(CShape *pShape) : m_pShape(pShape), m_pFigure(nullptr), m_hr(S_OK) {}

    STDMETHODIMP QueryInterface(REFIID, void **ppv) override
    {
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 1; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }

    STDMETHODIMP_(void) SetFillMode(D2D1_FILL_MODE mode) override
    {
        m_pShape->m_fillMode = mode == D2D1_FILL_MODE_WINDING ? MilFillMode::Winding : MilFillMode::Alternate;
    }
    STDMETHODIMP_(void) SetSegmentFlags(D2D1_PATH_SEGMENT) override {}
    STDMETHODIMP_(void) BeginFigure(D2D1_POINT_2F pt, D2D1_FIGURE_BEGIN begin) override
    {
        Check(m_pShape->AddFigure(m_pFigure));
        if (SUCCEEDED(m_hr))
        {
            m_pFigure->SetFillable(begin == D2D1_FIGURE_BEGIN_FILLED);
            Check(m_pFigure->StartAt(pt.x, pt.y));
        }
    }
    STDMETHODIMP_(void) AddLines(const D2D1_POINT_2F *prgPoints, UINT32 cPoints) override
    {
        for (UINT32 i = 0; i < cPoints && SUCCEEDED(m_hr); ++i)
            Check(m_pFigure->LineTo(prgPoints[i].x, prgPoints[i].y, false));
    }
    STDMETHODIMP_(void) AddBeziers(const D2D1_BEZIER_SEGMENT *prgBeziers, UINT32 cBeziers) override
    {
        for (UINT32 i = 0; i < cBeziers && SUCCEEDED(m_hr); ++i)
        {
            const MilPoint2F rgPoints[3] = {ToPoint(prgBeziers[i].point1), ToPoint(prgBeziers[i].point2),
                                            ToPoint(prgBeziers[i].point3)};
            Check(m_pFigure->AddSegments(3, 1, rgPoints, MilCoreSeg::TypeBezier, false));
        }
    }
    STDMETHODIMP_(void) EndFigure(D2D1_FIGURE_END end) override
    {
        if (SUCCEEDED(m_hr) && end == D2D1_FIGURE_END_CLOSED)
            Check(m_pFigure->Close());
    }
    STDMETHODIMP Close() override { return m_hr; }

    HRESULT GetResult() const { return m_hr; }

private:
    void Check(HRESULT hr)
    {
        if (SUCCEEDED(m_hr))
            m_hr = hr;
    }

    CShape *m_pShape;
    CFigureData *m_pFigure;
    HRESULT m_hr;
};

// The segments of a figure: fn(type, points), points[0] the segment's start.
template <typename Fn>
HRESULT ForEachSegment(const IFigureData &figure, Fn fn)
{
    if (figure.HasNoSegments() || !figure.SetToFirstSegment())
        return S_OK;
    MilPoint2F rgPoints[4];
    rgPoints[0] = figure.GetStartPoint();
    do
    {
        BYTE type;
        const MilPoint2F *pPoints;
        figure.GetCurrentSegment(type, pPoints);
        const UINT cPoints = type == MilCoreSeg::TypeBezier ? 3 : 1;
        memcpy(&rgPoints[1], pPoints, cPoints * sizeof(MilPoint2F));
        HRESULT hr = fn(type, rgPoints);
        if (FAILED(hr))
            return hr;
        rgPoints[0] = rgPoints[cPoints];
    } while (figure.SetToNextSegment());
    return S_OK;
}

// A Bezier's length up to each of c_cBezierSteps + 1 parameters.
void MeasureBezier(const MilPoint2F (&p)[4], float (&rgLengths)[c_cBezierSteps + 1])
{
    MilPoint2F ptPrevious = p[0];
    rgLengths[0] = 0.0f;
    for (UINT i = 1; i <= c_cBezierSteps; ++i)
    {
        MilPoint2F pt = BezierPoint(p, static_cast<float>(i) / c_cBezierSteps);
        rgLengths[i] = rgLengths[i - 1] + Distance(ptPrevious, pt);
        ptPrevious = pt;
    }
}

float ParameterAt(const float (&rgLengths)[c_cBezierSteps + 1], float rLength)
{
    UINT i = 1;
    while (i < c_cBezierSteps && rgLengths[i] < rLength)
        ++i;
    const float rStep = rgLengths[i] - rgLengths[i - 1];
    const float t = rStep > 0.0f ? (rLength - rgLengths[i - 1]) / rStep : 0.0f;
    return (i - 1 + (t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t))) / c_cBezierSteps;
}

// The part of a Bezier between two parameters.
void SplitBezier(const MilPoint2F (&p)[4], float t0, float t1, MilPoint2F (&result)[4])
{
    MilPoint2F q[4];
    memcpy(q, p, sizeof(q));
    for (UINT level = 3; level > 0; --level)            // what lies before t1
    {
        for (UINT i = 3; i > 3 - level; --i)
            q[i] = Lerp(q[i - 1], q[i], t1);
    }
    const float t = t1 > 0.0f ? t0 / t1 : 0.0f;
    for (UINT level = 3; level > 0; --level)            // what lies after t0 of it
    {
        for (UINT i = 0; i < level; ++i)
            q[i] = Lerp(q[i], q[i + 1], t);
    }
    memcpy(result, q, sizeof(q));
}

// The outline between two lengths of it, as open figures of pResult.
HRESULT AddRange(const CShapeBase &shape, float rFrom, float rTo, CShape *pResult)
{
    float rAt = 0.0f;
    for (UINT i = 0; i < shape.GetFigureCount(); ++i)
    {
        CFigureData *pFigure = nullptr;
        HRESULT hr = ForEachSegment(shape.GetFigure(i), [&](BYTE type, const MilPoint2F (&p)[4]) -> HRESULT {
            float rgLengths[c_cBezierSteps + 1];
            float rLength;
            const bool fBezier = type == MilCoreSeg::TypeBezier;
            if (fBezier)
                MeasureBezier(p, rgLengths);
            rLength = fBezier ? rgLengths[c_cBezierSteps] : Distance(p[0], p[1]);
            const float rStart = rFrom > rAt ? rFrom - rAt : 0.0f;
            const float rEnd = rTo < rAt + rLength ? rTo - rAt : rLength;
            rAt += rLength;
            if (!(rEnd > rStart))
                return S_OK;

            MilPoint2F part[4];
            if (fBezier)
            {
                SplitBezier(p, ParameterAt(rgLengths, rStart), ParameterAt(rgLengths, rEnd), part);
            }
            else
            {
                part[0] = Lerp(p[0], p[1], rStart / rLength);
                part[1] = Lerp(p[0], p[1], rEnd / rLength);
            }
            if (!pFigure)
            {
                HRESULT hrFigure = pResult->AddFigure(pFigure);
                if (SUCCEEDED(hrFigure))
                {
                    pFigure->SetFillable(shape.GetFigure(i).IsFillable());
                    hrFigure = pFigure->StartAt(part[0].X, part[0].Y);
                }
                if (FAILED(hrFigure))
                    return hrFigure;
            }
            return fBezier ? pFigure->AddSegments(3, 1, &part[1], MilCoreSeg::TypeBezier, false)
                           : pFigure->LineTo(part[1].X, part[1].Y, false);
        });
        if (FAILED(hr))
            return TraceHR(hr, 44650);
    }
    return S_OK;
}

float Length(const CShapeBase &shape)
{
    float rLength = 0.0f;
    for (UINT i = 0; i < shape.GetFigureCount(); ++i)
    {
        ForEachSegment(shape.GetFigure(i), [&](BYTE type, const MilPoint2F (&p)[4]) -> HRESULT {
            if (type == MilCoreSeg::TypeBezier)
            {
                float rgLengths[c_cBezierSteps + 1];
                MeasureBezier(p, rgLengths);
                rLength += rgLengths[c_cBezierSteps];
            }
            else
            {
                rLength += Distance(p[0], p[1]);
            }
            return S_OK;
        });
    }
    return rLength;
}

float Clamp01(float r)
{
    return r > 0.0f ? (r < 1.0f ? r : 1.0f) : 0.0f;
}

// Signed areas: each edge adds, to every pixel right of it on its rows, its height within the row, and to the pixels it
// crosses the part of them right of it; the running sum along a row is each pixel's winding, weighted by its area.
class CoverageBuffer
{
public:
    CoverageBuffer(float *pr, UINT cx, UINT cy) : m_pr(pr), m_cx(cx), m_cy(cy) {}

    void AddLine(float x0, float y0, float x1, float y1)
    {
        if (y0 == y1)
            return;
        float rSign = 1.0f;
        if (y0 > y1)
        {
            float t = x0; x0 = x1; x1 = t;
            t = y0; y0 = y1; y1 = t;
            rSign = -1.0f;
        }
        const float dxdy = (x1 - x0) / (y1 - y0);
        if (y0 < 0.0f)
        {
            x0 -= y0 * dxdy;
            y0 = 0.0f;
        }
        if (y1 > static_cast<float>(m_cy))
            y1 = static_cast<float>(m_cy);
        float x = x0;
        for (UINT y = static_cast<UINT>(y0); y < m_cy && static_cast<float>(y) < y1; ++y)
        {
            const float yTop = y0 > static_cast<float>(y) ? y0 : static_cast<float>(y);
            const float yBottom = y1 < static_cast<float>(y + 1) ? y1 : static_cast<float>(y + 1);
            const float xNext = x + dxdy * (yBottom - yTop);
            AddRow(m_pr + static_cast<SIZE_T>(y) * (m_cx + 2), x < xNext ? x : xNext, x < xNext ? xNext : x,
                   rSign * (yBottom - yTop));
            x = xNext;
        }
    }

private:
    // An edge from x0 to x1 (x0 <= x1) over the height d (signed) of one row.
    void AddRow(float *prRow, float x0, float x1, float d)
    {
        const float cx = static_cast<float>(m_cx);
        if (x0 >= cx)
            return;
        if (x1 <= 0.0f)
        {
            prRow[0] += d;
            return;
        }
        if (x0 < 0.0f || x1 > cx)                       // the parts outside: all of their height at the border
        {
            const float rPer = d / (x1 - x0);
            if (x0 < 0.0f)
            {
                prRow[0] += rPer * -x0;
                d -= rPer * -x0;
                x0 = 0.0f;
            }
            if (x1 > cx)
            {
                d -= rPer * (x1 - cx);
                x1 = cx;
            }
        }
        const UINT i0 = static_cast<UINT>(x0);
        const UINT i1 = static_cast<UINT>(ceilf(x1));
        if (i1 <= i0 + 1)
        {
            const float rMiddle = 0.5f * (x0 + x1) - i0;
            prRow[i0] += d * (1.0f - rMiddle);
            prRow[i0 + 1] += d * rMiddle;
            return;
        }
        // Over several pixels: the area right of the edge in each, as a difference from the one before.
        const float s = 1.0f / (x1 - x0);
        const float rFirst = 1.0f - (x0 - i0);
        const float a0 = 0.5f * s * rFirst * rFirst;
        const float rLast = x1 - i1 + 1.0f;
        const float am = 0.5f * s * rLast * rLast;
        prRow[i0] += d * a0;
        if (i1 == i0 + 2)
        {
            prRow[i0 + 1] += d * (1.0f - a0 - am);
        }
        else
        {
            const float a1 = s * (1.5f - (x0 - i0));
            prRow[i0 + 1] += d * (a1 - a0);
            for (UINT i = i0 + 2; i < i1 - 1; ++i)
                prRow[i] += d * s;
            const float a2 = a1 + (i1 - i0 - 3) * s;
            prRow[i1 - 1] += d * (1.0f - a2 - am);
        }
        prRow[i1] += d * am;
    }

    float *m_pr;                                        // rows of m_cx + 2
    UINT m_cx, m_cy;
};
}

HRESULT VectorShape::AddEllipse(CShape *pShape, float x, float y, float rx, float ry)
{
    HRESULT hr = S_OK;
    CFigureData *pFigure = nullptr;
    const float kx = rx * c_rArcToBezier, ky = ry * c_rArcToBezier;
    const MilPoint2F rgPoints[12] = {                   // as Direct2D goes round one: from the top, clockwise
        {x + kx, y - ry}, {x + rx, y - ky}, {x + rx, y}, {x + rx, y + ky}, {x + kx, y + ry}, {x, y + ry},
        {x - kx, y + ry}, {x - rx, y + ky}, {x - rx, y}, {x - rx, y - ky}, {x - kx, y - ry}, {x, y - ry},
    };
    IFC(pShape->AddFigure(pFigure), 44651);
    IFC(pFigure->StartAt(x, y - ry), 44652);
    IFC(pFigure->AddSegments(12, 4, rgPoints, MilCoreSeg::TypeBezier, true), 44653);
    IFC(pFigure->Close(), 44654);
Cleanup:
    return hr;
}

HRESULT VectorShape::AddLine(CShape *pShape, float x1, float y1, float x2, float y2)
{
    HRESULT hr = S_OK;
    CFigureData *pFigure = nullptr;
    IFC(pShape->AddFigure(pFigure), 44655);
    IFC(pFigure->StartAt(x1, y1), 44656);
    IFC(pFigure->LineTo(x2, y2, false), 44657);
Cleanup:
    return hr;
}

// 19041's CPathData::PushIntoSink (0x180220CC0). A segment: its type, flags, and two bytes of its own; its length (not
// used); its points. The sizes are Path::Segment::GetSize's (0x18021F908).
HRESULT VectorShape::AddPath(CShape *pShape, const BYTE *pbPath, UINT cbPath)
{
    enum { BeginFigure, EndFigure, Line, Arc, Quadratic, Cubic };
    static const UINT c_rgcb[] = {16, 8, 16, 28, 24, 32};
    HRESULT hr = S_OK;
    ID2D1PathGeometry *pGeometry = nullptr;
    ID2D1GeometrySink *pSink = nullptr;
    CShapeSink shapeSink(pShape);
    bool fFigure = false;
    ID2D1Factory *pFactory = GetFactory();
    if (!pFactory)
        IFCFAIL(E_NOTIMPL, 44658);
    IFC(pFactory->CreatePathGeometry(&pGeometry), 44659);
    IFC(pGeometry->Open(&pSink), 44660);
    for (UINT ib = 0; ib < cbPath;)
    {
        const BYTE *pb = pbPath + ib;
        const BYTE type = pb[0];
        // Direct2D fails a sink called out of order, but reads what it is given.
        if (type > Cubic || cbPath - ib < c_rgcb[type] || fFigure == (type == BeginFigure))
            IFCFAIL(E_INVALIDARG, 44661);
        ib += c_rgcb[type];
        if (pb[1] & 0x80)
            pSink->SetSegmentFlags(static_cast<D2D1_PATH_SEGMENT>(pb[1] & 0x7F));
        float r[6] = {};
        if (type != EndFigure)
            memcpy(r, pb + 8, c_rgcb[type] - 8);
        switch (type)
        {
        case BeginFigure:
            if (pb[2] & 0x80)
                pSink->SetFillMode(static_cast<D2D1_FILL_MODE>(pb[2] & 0x7F));
            pSink->BeginFigure(D2D1::Point2F(r[0], r[1]), pb[3] ? D2D1_FIGURE_BEGIN_HOLLOW : D2D1_FIGURE_BEGIN_FILLED);
            fFigure = true;
            break;
        case EndFigure:
            pSink->EndFigure(pb[2] ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
            fFigure = false;
            break;
        case Line:
            pSink->AddLine(D2D1::Point2F(r[0], r[1]));
            break;
        case Arc:
            pSink->AddArc(D2D1::ArcSegment(D2D1::Point2F(r[0], r[1]), D2D1::SizeF(r[2], r[3]), r[4],
                                           static_cast<D2D1_SWEEP_DIRECTION>(pb[2] != 0),
                                           static_cast<D2D1_ARC_SIZE>(pb[3] != 0)));
            break;
        case Quadratic:
            pSink->AddQuadraticBezier(
                D2D1::QuadraticBezierSegment(D2D1::Point2F(r[0], r[1]), D2D1::Point2F(r[2], r[3])));
            break;
        case Cubic:
            pSink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(r[0], r[1]), D2D1::Point2F(r[2], r[3]),
                                                 D2D1::Point2F(r[4], r[5])));
            break;
        }
    }
    if (fFigure)
        IFCFAIL(E_INVALIDARG, 44662);
    IFC(pSink->Close(), 44663);
    IFC(pGeometry->Simplify(D2D1_GEOMETRY_SIMPLIFICATION_OPTION_CUBICS_AND_LINES, nullptr, &shapeSink), 44664);
    IFC(shapeSink.GetResult(), 44665);
Cleanup:
    if (pSink)
        pSink->Release();
    if (pGeometry)
        pGeometry->Release();
    return hr;
}

bool VectorShape::IsTrimmed(float rStart, float rEnd)
{
    float rLength = Clamp01(rEnd) - Clamp01(rStart);
    if (rLength < 0.0f)
        rLength += 1.0f;
    return fabsf(rLength - 1.0f) >= 1.1920929e-7f;
}

HRESULT VectorShape::Trim(const CShapeBase &shape, float rStart, float rEnd, float rOffset, CShape *pResult)
{
    rStart = Clamp01(rStart);
    rEnd = Clamp01(rEnd);
    pResult->m_fillMode = shape.GetFillMode();
    if (fabsf(rEnd - rStart) < 1.1920929e-7f)
        return S_OK;
    rStart += rOffset;
    rEnd += rOffset;
    rStart -= floorf(rStart);
    rEnd -= floorf(rEnd);
    const float rLength = Length(shape);
    if (rStart < rEnd)
        return AddRange(shape, rStart * rLength, rEnd * rLength, pResult);
    HRESULT hr = AddRange(shape, rStart * rLength, rLength * 1.001f, pResult);
    return SUCCEEDED(hr) ? AddRange(shape, 0.0f, rEnd * rLength, pResult) : hr;
}

HRESULT VectorShape::Finish(CShape **ppShape, const ClipTransform &transform, float rStart, float rEnd, float rOffset)
{
    HRESULT hr = S_OK;
    CShape *pNew = nullptr;
    IFC(transform.Apply(**ppShape, &pNew), 44677);
    if (pNew)
    {
        pNew->m_fillMode = (*ppShape)->m_fillMode;
        delete *ppShape;
        *ppShape = pNew;
        pNew = nullptr;
    }
    if (IsTrimmed(rStart, rEnd))
    {
        pNew = HeapNew<CShape>();
        if (!pNew)
            IFCFAIL(E_OUTOFMEMORY, 44678);
        IFC(Trim(**ppShape, rStart, rEnd, rOffset, pNew), 44679);
        delete *ppShape;
        *ppShape = pNew;
        pNew = nullptr;
    }
Cleanup:
    if (pNew)
        delete pNew;
    return hr;
}

HRESULT VectorShape::Flatten(const CShapeBase &shape, CShape **ppFlat)
{
    HRESULT hr = S_OK;
    *ppFlat = nullptr;
    CShape *pFlat = HeapNew<CShape>();
    if (!pFlat)
        IFCFAIL(E_OUTOFMEMORY, 44686);
    pFlat->m_fillMode = shape.GetFillMode();
    for (UINT i = 0; i < shape.GetFigureCount(); ++i)
    {
        const IFigureData &figure = shape.GetFigure(i);
        CFigureData *pFigure = nullptr;
        if (figure.HasNoSegments())
            continue;
        IFC(pFlat->AddFigure(pFigure), 44687);
        pFigure->SetFillable(figure.IsFillable());
        IFC(pFigure->StartAt(figure.GetStartPoint().X, figure.GetStartPoint().Y), 44688);
        hr = ForEachSegment(figure, [&](BYTE type, const MilPoint2F (&p)[4]) -> HRESULT {
            if (type != MilCoreSeg::TypeBezier)
                return pFigure->LineTo(p[1].X, p[1].Y, false);
            HRESULT hrLine = S_OK;
            const UINT cSteps = GetChordCount(p);
            for (UINT k = 1; k <= cSteps && SUCCEEDED(hrLine); ++k)
            {
                const MilPoint2F pt = k == cSteps ? p[3] : BezierPoint(p, static_cast<float>(k) / cSteps);
                hrLine = pFigure->LineTo(pt.X, pt.Y, true);
            }
            return hrLine;
        });
        IFC(hr, 44689);
        if (figure.IsClosed())
            IFC(pFigure->Close(), 44690);
    }
    *ppFlat = pFlat;
    pFlat = nullptr;
Cleanup:
    if (pFlat)
        delete pFlat;
    return hr;
}

HRESULT VectorShape::Widen(const CShapeBase &shape, const VectorStroke &stroke, float rTolerance, CShape *pResult)
{
    HRESULT hr = S_OK;
    ID2D1PathGeometry *pGeometry = nullptr;
    ID2D1GeometrySink *pSink = nullptr;
    ID2D1StrokeStyle *pStyle = nullptr;
    float *prgDashes = nullptr;
    CShapeSink shapeSink(pResult);
    D2D1_STROKE_STYLE_PROPERTIES properties = {};
    ID2D1Factory *pFactory = GetFactory();
    if (!pFactory)
        IFCFAIL(E_NOTIMPL, 44666);
    if (!(stroke.rThickness > 0.0f))
        goto Cleanup;

    properties.startCap = static_cast<D2D1_CAP_STYLE>(stroke.startCap);
    properties.endCap = static_cast<D2D1_CAP_STYLE>(stroke.endCap);
    properties.dashCap = static_cast<D2D1_CAP_STYLE>(stroke.dashCap);
    properties.lineJoin = static_cast<D2D1_LINE_JOIN>(stroke.lineJoin);
    properties.miterLimit = stroke.rMiterLimit > 1.0f ? stroke.rMiterLimit : 1.0f;
    if (stroke.cDashes)
    {
        // Direct2D's dashes are in thicknesses.
        IFC(WPF::HrMalloc(0, sizeof(float), stroke.cDashes, &prgDashes), 44667);
        for (UINT i = 0; i < stroke.cDashes; ++i)
            prgDashes[i] = stroke.prgDashes[i] / stroke.rThickness;
        properties.dashStyle = D2D1_DASH_STYLE_CUSTOM;
        properties.dashOffset = stroke.rDashOffset / stroke.rThickness;
    }
    IFC(pFactory->CreateStrokeStyle(&properties, prgDashes, stroke.cDashes, &pStyle), 44668);

    IFC(pFactory->CreatePathGeometry(&pGeometry), 44669);
    IFC(pGeometry->Open(&pSink), 44670);
    for (UINT i = 0; i < shape.GetFigureCount(); ++i)
    {
        const IFigureData &figure = shape.GetFigure(i);
        if (figure.HasNoSegments())
            continue;
        pSink->BeginFigure(ToPoint(figure.GetStartPoint()), D2D1_FIGURE_BEGIN_FILLED);
        ForEachSegment(figure, [&](BYTE type, const MilPoint2F (&p)[4]) -> HRESULT {
            if (type == MilCoreSeg::TypeBezier)
                pSink->AddBezier(D2D1::BezierSegment(ToPoint(p[1]), ToPoint(p[2]), ToPoint(p[3])));
            else
                pSink->AddLine(ToPoint(p[1]));
            return S_OK;
        });
        pSink->EndFigure(figure.IsClosed() ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    }
    IFC(pSink->Close(), 44671);
    IFC(pGeometry->Widen(stroke.rThickness * stroke.rScale, pStyle, nullptr, rTolerance, &shapeSink), 44672);
    IFC(shapeSink.GetResult(), 44673);
    pResult->m_fillMode = MilFillMode::Winding;
Cleanup:
    if (prgDashes)
        WPF::g_pProcessHeap->Free(prgDashes);
    if (pStyle)
        pStyle->Release();
    if (pSink)
        pSink->Release();
    if (pGeometry)
        pGeometry->Release();
    return hr;
}

bool VectorShape::GetBounds(const CShapeBase &shape, const CBaseMatrix *pMatrix, CMilRectF *prc)
{
    bool fAny = false;
    const auto add = [&](const MilPoint2F &pt) {
        if (!fAny)
            *prc = CMilRectF(pt.X, pt.Y, pt.X, pt.Y);
        fAny = true;
        prc->left = pt.X < prc->left ? pt.X : prc->left;
        prc->top = pt.Y < prc->top ? pt.Y : prc->top;
        prc->right = pt.X > prc->right ? pt.X : prc->right;
        prc->bottom = pt.Y > prc->bottom ? pt.Y : prc->bottom;
    };
    const auto map = [&](const MilPoint2F &pt) -> MilPoint2F {
        if (!pMatrix)
            return pt;
        const float *m = pMatrix->m;
        return {pt.X * m[0] + pt.Y * m[4] + m[12], pt.X * m[1] + pt.Y * m[5] + m[13]};
    };
    for (UINT i = 0; i < shape.GetFigureCount(); ++i)
    {
        ForEachSegment(shape.GetFigure(i), [&](BYTE type, const MilPoint2F (&p)[4]) -> HRESULT {
            const MilPoint2F q[4] = {map(p[0]), map(p[1]), map(p[2]), map(p[3])};
            add(q[0]);
            if (type != MilCoreSeg::TypeBezier)
            {
                add(q[1]);
                return S_OK;
            }
            const UINT cSteps = GetChordCount(q);
            for (UINT k = 1; k <= cSteps; ++k)
                add(k == cSteps ? q[3] : BezierPoint(q, static_cast<float>(k) / cSteps));
            return S_OK;
        });
    }
    return fAny;
}

HRESULT VectorShape::CreateCoverage(const CShapeBase &shape, const CBaseMatrix &matrix, const RECT &rc,
                                    IMILBitmapSource **ppBitmap)
{
    HRESULT hr = S_OK;
    float *prCoverage = nullptr;
    CSystemMemoryBitmap *pBitmap = nullptr;
    const UINT cx = rc.right - rc.left, cy = rc.bottom - rc.top;
    const SIZE_T cCells = (static_cast<SIZE_T>(cx) + 2) * cy;
    const float left = static_cast<float>(rc.left), top = static_cast<float>(rc.top);
    const bool fAlternate = shape.GetFillMode() == MilFillMode::Alternate;
    *ppBitmap = nullptr;

    IFC(WPF::HrMalloc(0, sizeof(float), cCells, &prCoverage), 44674);
    memset(prCoverage, 0, cCells * sizeof(float));
    {
        CoverageBuffer buffer(prCoverage, cx, cy);
        const auto toDevice = [&](const MilPoint2F &pt) -> MilPoint2F {
            return {pt.X * matrix.m[0] + pt.Y * matrix.m[4] + matrix.m[12] - left,
                    pt.X * matrix.m[1] + pt.Y * matrix.m[5] + matrix.m[13] - top};
        };
        for (UINT i = 0; i < shape.GetFigureCount(); ++i)
        {
            const IFigureData &figure = shape.GetFigure(i);
            if (figure.HasNoSegments() || !figure.IsFillable())
                continue;
            const MilPoint2F ptStart = toDevice(figure.GetStartPoint());
            MilPoint2F ptAt = ptStart;
            ForEachSegment(figure, [&](BYTE type, const MilPoint2F (&p)[4]) -> HRESULT {
                if (type != MilCoreSeg::TypeBezier)
                {
                    const MilPoint2F pt = toDevice(p[1]);
                    buffer.AddLine(ptAt.X, ptAt.Y, pt.X, pt.Y);
                    ptAt = pt;
                    return S_OK;
                }
                const MilPoint2F q[4] = {ptAt, toDevice(p[1]), toDevice(p[2]), toDevice(p[3])};
                const UINT cSteps = GetChordCount(q);
                for (UINT k = 1; k <= cSteps; ++k)
                {
                    const MilPoint2F pt = k == cSteps ? q[3] : BezierPoint(q, static_cast<float>(k) / cSteps);
                    buffer.AddLine(ptAt.X, ptAt.Y, pt.X, pt.Y);
                    ptAt = pt;
                }
                return S_OK;
            });
            buffer.AddLine(ptAt.X, ptAt.Y, ptStart.X, ptStart.Y);
        }
    }

    pBitmap = HeapNew<CSystemMemoryBitmap>();
    if (!pBitmap)
        IFCFAIL(E_OUTOFMEMORY, 44675);
    pBitmap->AddRef();
    IFC(pBitmap->HrInit(cx, cy, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB), 44676);
    for (UINT y = 0; y < cy; ++y)
    {
        const float *prRow = prCoverage + static_cast<SIZE_T>(y) * (cx + 2);
        DWORD *pdwRow = reinterpret_cast<DWORD *>(pBitmap->m_pPixels + static_cast<SIZE_T>(y) * pBitmap->m_stride);
        float r = 0.0f;
        for (UINT x = 0; x < cx; ++x)
        {
            r += prRow[x];
            float rCoverage = fabsf(r);
            if (fAlternate)
            {
                rCoverage -= 2.0f * floorf(rCoverage * 0.5f);
                if (rCoverage > 1.0f)
                    rCoverage = 2.0f - rCoverage;
            }
            const DWORD b = static_cast<DWORD>(Clamp01(rCoverage) * 255.0f + 0.5f);
            pdwRow[x] = b * 0x01010101;
        }
    }
    *ppBitmap = pBitmap->GetIMILBitmap();
    pBitmap = nullptr;
Cleanup:
    if (prCoverage)
        WPF::g_pProcessHeap->Free(prCoverage);
    if (pBitmap)
        pBitmap->Release();
    return hr;
}
