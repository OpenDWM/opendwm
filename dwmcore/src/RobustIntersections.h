#pragma once

// docs/RobustIntersections.md: exact segment intersection tests and orderings for CScanner. Every decision first tries
// double arithmetic behind a precision guard (inputs up to 2^26), then outward-rounded intervals (CIntegralInterval),
// then exact integers (CZ64 / CZ128 / CZ192).

#include "MilMath.h"

namespace RobustIntersections
{
    enum SIGNINDICATOR
    {
        SIGN_NEGATIVE = -1,     // (guess: names)
        SIGN_ZERO = 0,
        SIGN_POSITIVE = 1,
    };

    // The interval comparisons return COMPARISON_UNDETERMINED (255) when the intervals overlap.
    const int COMPARISON_UNDETERMINED = 255;

    // The thresholds (Globals.md section 5.3): 2^26 keeps the products of two coordinate differences exact in double;
    // above 2^53 (qword_7FF4E189188, 2^33 * 2^20 set by the static initializer 0x7FF4E106FCC) doubles are no longer
    // all integers, so intervals are widened by one ulp and equal products are compared exactly.
    const double c_rExactGuard = 67108864.0;            // 2^26 (0x7FF4E17E2F0)
    const double c_rIntegerLimit = 9007199254740992.0;  // 2^53

    // ---- Exact integers ------------------------------------------------------------------------------------------

    // Sign and magnitude, 32-bit digits, least significant first. The derived classes differ only in their capacity.
    class CZBase
    {
    public:
        // 0x7FF4E170EFC RobustIntersections::CZ192::Compare (the binary's only compare, also used on CZ64 and CZ128
        // values: the layout is shared)
        COMPARISON Compare(const CZBase &other) const;

    protected:
        UINT GetDigitCount() const;
        // 0x7FF4E171454 RobustIntersections::CZ128::SetSignAndFirstTwoDigits (also used by CZ192)
        void SetSignAndFirstTwoDigits(double value);

    public:
        UINT m_cDigits;     // +0x00 capacity
        int m_sign;         // +0x04 -1, 0 or 1
        UINT *m_pDigits;    // +0x08 the inline digits at +0x10
    };

    class CZ64 : public CZBase
    {
    public:
        CZ64(double value);
        CZ64 &Multiply(const CZ64 &other);

    private:
        UINT m_rgDigits[3];     // +0x10
    };
    static_assert(sizeof(CZ64) == 0x20, "CZ64 layout");

    class CZ128 : public CZBase
    {
    public:
        CZ128(double value);
        CZ128 &Multiply(const CZ128 &other);

    private:
        UINT m_rgDigits[5];     // +0x10
    };
    static_assert(sizeof(CZ128) == 0x28, "CZ128 layout");

    class CZ192 : public CZBase
    {
    public:
        CZ192(double value);
        CZ192 &Multiply(const CZ192 &other);
        CZ192 &Add(const CZ192 &other);
        CZ192 &Subtract(CZ192 &other);

    private:
        UINT m_rgDigits[8];     // +0x10 seven digits; the eighth (the original's padding) takes the carry of a
                                //       full-width Add
    };
    static_assert(sizeof(CZ192) == 0x30, "CZ192 layout");

    // ---- Intervals -----------------------------------------------------------------------------------------------

    // [lo, hi], widened by one ulp outward whenever a bound exceeds 2^53 in magnitude.
    class CIntegralInterval
    {
    public:
        CIntegralInterval() {}
        CIntegralInterval(double value) : m_lo(value), m_hi(value) {}
        CIntegralInterval(double a, double b, double c, double d);     // the interval of a*d - b*c

        CIntegralInterval &Add(const CIntegralInterval &other);
        CIntegralInterval &Multiply(const CIntegralInterval &other);

        double m_lo;    // +0x00
        double m_hi;    // +0x08
    };
    static_assert(sizeof(CIntegralInterval) == 16, "CIntegralInterval layout");

    // ---- Segment pairs -------------------------------------------------------------------------------------------

    // Segment AB (the first argument of PairwiseIntersect, {x0, y0, x1, y1}) against segment CD (the second).
    class CLineSegmentIntersection
    {
    public:
        enum KIND
        {
            KIND_NONE = 0,          // no intersection
            KIND_COLLINEAR = 1,     // collinear segments that share more than an end point of AB (guess: name)
            KIND_TRANSVERSE = 2,    // one crossing point
            KIND_UNKNOWN = 3,       // not computed (Reset, Initialize)
        };

        enum LOCATION
        {
            LOCATION_START = 0,     // the crossing is the segment's start point
            LOCATION_INTERIOR = 1,
            LOCATION_END = 2,
            LOCATION_UNKNOWN = 3,
        };

        enum REGION
        {
            REGION_OPPOSITE = 0,    // the point is behind the origin
            REGION_ORIGIN = 1,
            REGION_INSIDE = 2,      // strictly between the origin and the reference vector
            REGION_END = 3,         // at the reference vector's end
            REGION_BEYOND = 4,
        };

        enum PAIRING
        {
            PAIRING_AB_AB = 0,      // both crossings parameterized along their AB (guess: names)
            PAIRING_AB_CD = 1,      // the first along AB, the second along its CD
            PAIRING_CD_AB = 2,
            PAIRING_CD_CD = 3,
        };

        // The side of a point relative to a directed line (the PDB's SIDEINDICATOR; the values are SIGNINDICATOR's:
        // 1 left, 0 on the line, -1 right).
        typedef SIGNINDICATOR SIDEINDICATOR;

        CLineSegmentIntersection();
        void Initialize();

        KIND PairwiseIntersect(const double *const prgAB, const double *const prgCD, LOCATION &locAB, LOCATION &locCD);
        double ParameterAlongAB() const;
        double ParameterAlongCD() const;
        SIDEINDICATOR LocateTransverseIntersectionRelativeToLine(const double *const prgLine) const;
        void GetTransverseIntersectionYSpan(double *const prgSpan) const;

        static SIDEINDICATOR LocatePointRelativeToLine(const double *const pPoint, const double *const prgLine);
        static COMPARISON YXSortTransverseIntersectionPair(const CLineSegmentIntersection &a,
                                                           const CLineSegmentIntersection &b);
        static COMPARISON YXSortTransverseIntersectionAndPoint(const CLineSegmentIntersection &a,
                                                               const double *const pPoint);
        static COMPARISON SortTransverseIntersectionsAlongCommonLineSegment(const CLineSegmentIntersection &a,
                                                                            const CLineSegmentIntersection &b,
                                                                            PAIRING pairing);
        static COMPARISON LambdaABSortTransverseIntersectionPair(const CLineSegmentIntersection &a,
                                                                 const CLineSegmentIntersection &b);
        static COMPARISON LambdaCDSortTransverseIntersectionPair(const CLineSegmentIntersection &a,
                                                                 const CLineSegmentIntersection &b);

        KIND GetKind() const { return m_kind; }
        LOCATION GetLocationOnAB() const { return m_locAB; }
        LOCATION GetLocationOnCD() const { return m_locCD; }

    private:
        friend struct RobustIntersectionsTestAccess;    // tests/GeometryTests.cpp

        void Reset();
        COMPARISON CompareDeterminantABDCandDeterminantACDC();
        COMPARISON CompareDeterminantABDCandDeterminantABAC();
        void ComputeIntersectionPointYCoordinateInterval(double &lo, double &hi) const;
        bool GetTransverseIntersectionWhenNotOnOpenSegments(double *const pPoint) const;
        void SetToSwappedTransverseIntersection(const CLineSegmentIntersection &other);

        static REGION ComputeRegionWhenPointPIsOnAB(double refX, double refY, double x, double y);
        static COMPARISON YXSortSpecificPosition(const CLineSegmentIntersection &a, const CLineSegmentIntersection &b);
        static COMPARISON YXSortTransverseIntersectionPairUsingIntervalArithmetic(const CLineSegmentIntersection &a,
                                                                                  const CLineSegmentIntersection &b);
        static COMPARISON YXSortTransverseIntersectionPairUsingExactArithmetic(const CLineSegmentIntersection &a,
                                                                               const CLineSegmentIntersection &b);
        static COMPARISON YXSortTransverseIntersectionAndPointUsingIntervalArithmetic(const CLineSegmentIntersection &a,
                                                                                      const double *const pPoint,
                                                                                      bool fXOnly);
        static COMPARISON YXSortTransverseIntersectionAndPointUsingExactArithmetic(const CLineSegmentIntersection &a,
                                                                                   const double *const pPoint,
                                                                                   bool fXOnly);
        static COMPARISON LambdaABSortTransverseIntersectionPairUsingIntervalArithmetic(const CLineSegmentIntersection &a,
                                                                                        const CLineSegmentIntersection &b);
        static COMPARISON LambdaABSortTransverseIntersectionPairUsingExactArithmetic(const CLineSegmentIntersection &a,
                                                                                     const CLineSegmentIntersection &b);
        static COMPARISON LambdaCDSortTransverseIntersectionPairUsingIntervalArithmetic(const CLineSegmentIntersection &a,
                                                                                        const CLineSegmentIntersection &b);
        static COMPARISON LambdaCDSortTransverseIntersectionPairUsingExactArithmetic(const CLineSegmentIntersection &a,
                                                                                     const CLineSegmentIntersection &b);

    public:
        double m_abX, m_abY;    // +0x00 B - A
        double m_dcX, m_dcY;    // +0x10 C - D (CD reversed)
        double m_acX, m_acY;    // +0x20 C - A
        double m_aX, m_aY;      // +0x30 A
        double m_det1;          // +0x40 det(AB, DC) = abX*dcY - abY*dcX
        double m_det2;          // +0x48 det(AC, DC) (the crossing's parameter along AB is det2 / det1)
        double m_det3;          // +0x50 det(AB, AC) (along CD: det3 / det1)
        KIND m_kind;            // +0x58
        LOCATION m_locAB;       // +0x5C
        LOCATION m_locCD;       // +0x60
        int m_sign1;            // +0x64 the signs of the determinants
        int m_sign2;            // +0x68
        int m_sign3;            // +0x6C
        bool m_fExact1;         // +0x70 the determinant's double is exact (inputs within 2^26)
        bool m_fExact2;         // +0x71
        bool m_fExact3;         // +0x72
    };
    static_assert(offsetof(CLineSegmentIntersection, m_kind) == 0x58, "CLineSegmentIntersection layout");
    static_assert(offsetof(CLineSegmentIntersection, m_fExact3) == 0x72, "CLineSegmentIntersection layout");
    static_assert(sizeof(CLineSegmentIntersection) == 0x78, "CLineSegmentIntersection layout");
}

// Globals.md section 5.3: the sign of a*d - b*c, exact.
RobustIntersections::SIGNINDICATOR ComputeDeterminantExactSign(double a, double b, double c, double d, double *pDet);
RobustIntersections::SIGNINDICATOR ComputeDeterminantExactSign(double a, double b, double c, double d);
