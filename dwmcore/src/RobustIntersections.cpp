// docs/RobustIntersections.md: exact segment intersection tests and orderings.

#include "RobustIntersections.h"

namespace RobustIntersections
{

// ---------------------------------------------------------------------------------------------------------------------
// Digit arithmetic

// 0x7FF4E170BE4 (sub_7FF4E170BE4)
// Compares two magnitudes given as digit arrays; leading zero digits are ignored.
static int CompareDigits(const UINT *pA, UINT cA, const UINT *pB, UINT cB)
{
    while (cA && pA[cA - 1] == 0)
        cA--;
    int nA = cA ? (int)cA : 1;
    while (cB && pB[cB - 1] == 0)
        cB--;
    int nB = cB ? (int)cB : 1;

    if (nA != nB)
        return nA > nB ? 1 : -1;

    int result = 0;
    for (int i = nA - 1; i >= 0 && result == 0; i--)
    {
        result = -(pB[i] != pA[i]);
        if (pA[i] > pB[i])
            result = 1;
    }
    return result;
}

// 0x7FF4E170C9C (sub_7FF4E170C9C)
// Schoolbook multiply-accumulate: dest[0..cDest) += a * b. Returns the carries out of dest.
static UINT MultiplyDigits(UINT *pDest, int cDest, const UINT *pA, int cA, const UINT *pB, int cB)
{
    UINT carriesOut = 0;
    int cRest = cDest - cA;     // digits of dest above the current row
    for (int j = 0; j < cB; j++, pDest++, cRest--)
    {
        UINT64 carry = 0;
        UINT *p = pDest;
        if (pB[j] == 1)
        {
            for (int i = 0; i < cA; i++)
            {
                UINT64 sum = (UINT64)pA[i] + p[0] + carry;
                *p++ = (UINT)sum;
                carry = sum >> 32;
            }
            if (cRest)
            {
                int n = cRest;
                bool fOverflow = false;
                if ((UINT)carry)
                {
                    for (;;)
                    {
                        if (--n < 0)
                            break;
                        if (++*p++ != 0)
                            break;
                    }
                    fOverflow = n < 0;
                }
                carry = fOverflow;
            }
        }
        else if (pB[j] != 0)
        {
            UINT64 digit = pB[j];
            for (int i = 0; i < cA; i++)
            {
                UINT64 sum = digit * pA[i] + p[0] + carry;
                *p++ = (UINT)sum;
                carry = sum >> 32;
            }
            for (int i = 0; i < cRest; i++)
            {
                UINT64 sum = (UINT64)p[0] + carry;
                *p++ = (UINT)sum;
                carry = sum >> 32;
            }
        }
        carriesOut += (UINT)carry;
    }
    return carriesOut;
}

// The original's CZ64 / CZ128 constructors truncate with cvttsd2si (64-bit): values from 2^63 give 0x8000000000000000.
static UINT64 TruncateToUInt64(double value)
{
    return (UINT64)(__int64)value;
}

// ---------------------------------------------------------------------------------------------------------------------
// CZBase, CZ64, CZ128, CZ192

// 0x7FF4E171420 RobustIntersections::CZBase::GetDigitCount
// The number of significant digits, at least 1.
UINT CZBase::GetDigitCount() const
{
    UINT c = m_cDigits;
    while (c && m_pDigits[c - 1] == 0)
        c--;
    return c ? c : 1;
}

// 0x7FF4E171454 RobustIntersections::CZ128::SetSignAndFirstTwoDigits
// The sign, and the truncated magnitude as digits 0 and 1 (magnitudes from 2^63 to 2^64 go through a subtraction).
void CZBase::SetSignAndFirstTwoDigits(double value)
{
    const double c_r2To63 = 9223372036854775808.0;
    UINT64 magnitude;
    if (value > 0.0)
    {
        UINT64 high = 0;
        if (value > c_r2To63)
        {
            value -= c_r2To63;
            if (value < c_r2To63)
                high = 0x8000000000000000ull;
        }
        magnitude = high + TruncateToUInt64(value);
        m_sign = 1;
    }
    else if (value < 0.0)
    {
        value = -value;
        UINT64 high = 0;
        if (value > c_r2To63)
        {
            value -= c_r2To63;
            if (value < c_r2To63)
                high = 0x8000000000000000ull;
        }
        magnitude = high + TruncateToUInt64(value);
        m_sign = -1;
    }
    else
    {
        magnitude = 0;
        m_sign = 0;
    }
    UINT *pDigits = reinterpret_cast<UINT *>(this + 1);    // the inline digits at +0x10
    pDigits[0] = (UINT)magnitude;
    pDigits[1] = (UINT)(magnitude >> 32);
}

// 0x7FF4E170EFC RobustIntersections::CZ192::Compare
COMPARISON CZBase::Compare(const CZBase &other) const
{
    if (m_sign > other.m_sign)
        return GREATER;
    if (m_sign < other.m_sign)
        return LESS;
    if (m_sign > 0)
        return (COMPARISON)CompareDigits(m_pDigits, m_cDigits, other.m_pDigits, other.m_cDigits);
    if (m_sign < 0)
        return (COMPARISON)CompareDigits(other.m_pDigits, other.m_cDigits, m_pDigits, m_cDigits);
    return EQUAL;
}

// 0x7FF4E170DD0 RobustIntersections::CZ64::CZ64
// One digit: the magnitude truncated to 32 bits (the exact paths only see values below 2^31).
CZ64::CZ64(double value)
{
    m_cDigits = 3;
    m_sign = 0;
    m_pDigits = nullptr;
    m_rgDigits[0] = m_rgDigits[1] = m_rgDigits[2] = 0;
    if (value > 0.0)
    {
        m_sign = 1;
        m_rgDigits[0] = (UINT)TruncateToUInt64(value);
    }
    else if (value < 0.0)
    {
        m_sign = -1;
        m_rgDigits[0] = (UINT)TruncateToUInt64(-value);
    }
    m_pDigits = m_rgDigits;
}

// 0x7FF4E170E30 RobustIntersections::CZ64::Multiply
// Multiplies the low digits into a two-digit product.
CZ64 &CZ64::Multiply(const CZ64 &other)
{
    UINT rgProduct[2] = {0, 0};
    MultiplyDigits(rgProduct, 2, m_pDigits, 1, other.m_pDigits, 1);
    m_pDigits[0] = rgProduct[0];
    m_pDigits[1] = rgProduct[1];
    m_sign *= other.m_sign;
    return *this;
}

// 0x7FF4E170EA0 RobustIntersections::CZ128::CZ128
CZ128::CZ128(double value)
{
    m_sign = 0;
    m_cDigits = 5;
    memset(m_rgDigits, 0, sizeof(m_rgDigits));
    SetSignAndFirstTwoDigits(value);
    m_pDigits = m_rgDigits;
}

// 0x7FF4E170F50 RobustIntersections::CZ128::Multiply
// The original zeroes only 4 digits of its 6-digit temporary; products of CZ128 values never need more.
CZ128 &CZ128::Multiply(const CZ128 &other)
{
    int cA = (int)GetDigitCount();
    int cB = (int)other.GetDigitCount();
    UINT rgProduct[6] = {};
    MultiplyDigits(rgProduct, cA + cB, m_pDigits, cA, other.m_pDigits, cB);
    memcpy(m_pDigits, rgProduct, 4 * (UINT)(cA + cB));
    m_sign *= other.m_sign;
    return *this;
}

// 0x7FF4E170FFC RobustIntersections::CZ192::CZ192
CZ192::CZ192(double value)
{
    m_sign = 0;
    m_cDigits = 7;
    memset(m_rgDigits, 0, 7 * sizeof(UINT));
    SetSignAndFirstTwoDigits(value);
    m_pDigits = m_rgDigits;
}

// 0x7FF4E171374 RobustIntersections::CZ192::Multiply
// The original zeroes only 6 digits of its 10-digit temporary; the predicates' products never need more.
CZ192 &CZ192::Multiply(const CZ192 &other)
{
    int cA = (int)GetDigitCount();
    int cB = (int)other.GetDigitCount();
    UINT rgProduct[10] = {};
    MultiplyDigits(rgProduct, cA + cB, m_pDigits, cA, other.m_pDigits, cB);
    memcpy(m_pDigits, rgProduct, 4 * (UINT)(cA + cB));
    m_sign *= other.m_sign;
    return *this;
}

// 0x7FF4E171058 RobustIntersections::CZ192::Add
// Same signs add the magnitudes (written back with one more digit, which can reach the padding digit); different
// signs subtract the smaller magnitude from the larger and take its sign.
CZ192 &CZ192::Add(const CZ192 &other)
{
    int cThis = (int)GetDigitCount();
    int cOther = (int)other.GetDigitCount();
    UINT rgSum[10];
    memset(rgSum, 0, 7 * sizeof(UINT));
    const UINT *pOther = other.m_pDigits;

    int cmp = CompareDigits(m_pDigits, cThis, pOther, cOther);
    if (m_sign == other.m_sign)
    {
        // The larger operand is copied, then the smaller one is added to it.
        const UINT *pLarge = pOther, *pSmall = m_pDigits;
        int cLarge = cOther, cSmall = cThis;
        if (cmp != -1)
        {
            pLarge = m_pDigits;
            pSmall = pOther;
            cLarge = cThis;
            cSmall = cOther;
        }
        memcpy(rgSum, pLarge, 4 * cLarge);
        rgSum[cLarge] = 0;

        UINT64 carry = 0;
        UINT *p = rgSum;
        for (int i = 0; i < cSmall; i++)
        {
            UINT64 sum = (UINT64)pSmall[i] + p[0] + carry;
            *p++ = (UINT)sum;
            carry = sum >> 32;
        }
        int n = cLarge - cSmall + 1;
        if (n && (UINT)carry)
        {
            for (;;)
            {
                if (--n < 0)
                    break;
                if (++*p++ != 0)
                    break;
            }
        }
        memcpy(m_pDigits, rgSum, 4 * (UINT)(cLarge + 1));
    }
    else if (cmp == -1)
    {
        // |this| < |other|: other - this, with other's sign.
        memcpy(rgSum, pOther, 4 * cOther);
        UINT *p = rgSum;
        int n = cOther - cThis;
        UINT64 carry = 1;
        for (int i = 0; i < cThis; i++)
        {
            UINT64 sum = (UINT64)p[0] + (UINT)~m_pDigits[i] + carry;
            *p++ = (UINT)sum;
            carry = sum >> 32;
        }
        if (n && (UINT)carry != 1)
        {
            for (;;)
            {
                if (--n < 0)
                    break;
                if ((*p++)-- != 0)
                    break;
            }
        }
        memcpy(m_pDigits, rgSum, 4 * cOther);
        m_sign = other.m_sign;
    }
    else if (cmp == 1)
    {
        // |this| > |other|: this - other in place.
        UINT *p = m_rgDigits;
        int n = cThis - cOther;
        UINT64 carry = 1;
        for (int i = 0; i < cOther; i++)
        {
            UINT64 sum = (UINT64)(UINT)~pOther[i] + p[0] + carry;
            *p++ = (UINT)sum;
            carry = sum >> 32;
        }
        if (n && (UINT)carry != 1)
        {
            for (;;)
            {
                if (--n < 0)
                    break;
                if ((*p++)-- != 0)
                    break;
            }
        }
    }
    else
    {
        m_sign = 0;
        memset(m_pDigits, 0, 4 * m_cDigits);
    }
    return *this;
}

// 0x7FF4E171318 RobustIntersections::CZ192::Subtract
// Adds the negated operand (its sign is flipped for the call and restored).
CZ192 &CZ192::Subtract(CZ192 &other)
{
    if (this == &other)
    {
        m_sign = 0;
        memset(m_pDigits, 0, 4 * m_cDigits);
    }
    else
    {
        other.m_sign = -other.m_sign;
        Add(other);
        other.m_sign = -other.m_sign;
    }
    return *this;
}

// ---------------------------------------------------------------------------------------------------------------------
// CIntegralInterval

static UINT64 DoubleBits(double value)
{
    UINT64 bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static double DoubleFromBits(UINT64 bits)
{
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

// One ulp toward -infinity (bit arithmetic; zero gives -denorm_min).
static double NextDown(double value)
{
    UINT64 bits = DoubleBits(value);
    if (bits & 0x8000000000000000ull)
        bits++;
    else if (bits & 0x7FFFFFFFFFFFFFFFull)
        bits--;
    else
        bits = 0x8000000000000001ull;
    return DoubleFromBits(bits);
}

// One ulp toward +infinity (zero gives +denorm_min).
static double NextUp(double value)
{
    UINT64 bits = DoubleBits(value);
    if (bits & 0x8000000000000000ull)
    {
        if (bits & 0x7FFFFFFFFFFFFFFFull)
            bits--;
        else
            bits = 1;
    }
    else
    {
        bits++;
    }
    return DoubleFromBits(bits);
}

// Widens the bounds that are beyond 2^53, where doubles stop being exact integers.
static void RoundOutIfBig(CIntegralInterval &interval)
{
    if (fabs(interval.m_lo) > c_rIntegerLimit)
        interval.m_lo = NextDown(interval.m_lo);
    if (fabs(interval.m_hi) > c_rIntegerLimit)
        interval.m_hi = NextUp(interval.m_hi);
}

// 0x7FF4E170A04 RobustIntersections::CIntegralInterval::CIntegralInterval
CIntegralInterval::CIntegralInterval(double a, double b, double c, double d)
{
    double p = a * d;
    double q = b * c;
    m_hi = p;
    m_lo = p;
    if (fabs(p) > c_rIntegerLimit)
    {
        m_lo = NextDown(p);
        m_hi = NextUp(p);
    }
    double qLo = q, qHi = q;
    if (fabs(q) > c_rIntegerLimit)
    {
        qLo = NextDown(q);
        qHi = NextUp(q);
    }
    m_lo = m_lo - qHi;
    m_hi = m_hi - qLo;
    RoundOutIfBig(*this);
}

// 0x7FF4E170718 RobustIntersections::CIntegralInterval::Add
CIntegralInterval &CIntegralInterval::Add(const CIntegralInterval &other)
{
    m_lo = other.m_lo + m_lo;
    m_hi = other.m_hi + m_hi;
    RoundOutIfBig(*this);
    return *this;
}

// 0x7FF4E1707F4 RobustIntersections::CIntegralInterval::Multiply
// The end points come from the signs of the bounds (the usual nine cases).
CIntegralInterval &CIntegralInterval::Multiply(const CIntegralInterval &other)
{
    double a0 = m_lo, a1 = m_hi;
    double b0 = other.m_lo, b1 = other.m_hi;
    if ((a0 == 0.0 && a1 == 0.0) || (b0 == 0.0 && b1 == 0.0))
    {
        m_lo = 0.0;
        m_hi = 0.0;
        return *this;
    }

    if (a0 < 0.0)
    {
        if (a1 > 0.0)
        {
            if (b0 >= 0.0)
            {
                m_lo = a0 * b1;
                m_hi = a1 * b1;
            }
            else if (b1 > 0.0)
            {
                double lo1 = b0 * a1, lo2 = b1 * a0;
                double hi1 = b0 * a0, hi2 = b1 * a1;
                m_lo = lo1 <= lo2 ? lo1 : lo2;
                m_hi = hi1 <= hi2 ? hi2 : hi1;
            }
            else
            {
                m_hi = b0 * a0;
                m_lo = b0 * a1;
            }
        }
        else
        {
            if (b0 >= 0.0)
            {
                m_lo = a0 * b1;
                m_hi = a1 * b0;
            }
            else
            {
                m_hi = b0 * a0;
                if (b1 > 0.0)
                    m_lo = a0 * b1;
                else
                    m_lo = b1 * a1;
            }
        }
    }
    else if (b0 < 0.0)
    {
        if (b1 > 0.0)
        {
            m_lo = b0 * a1;
            m_hi = a1 * b1;
        }
        else
        {
            m_hi = b1 * a0;
            m_lo = b0 * a1;
        }
    }
    else
    {
        m_lo = b0 * a0;
        m_hi = b1 * a1;
    }
    RoundOutIfBig(*this);
    return *this;
}

// sign(a - b) when the intervals are disjoint, EQUAL when both are the same single value, else undetermined (the
// comparison the interval predicates inline).
static int CompareIntervals(const CIntegralInterval &a, const CIntegralInterval &b)
{
    if (a.m_hi < b.m_lo || b.m_hi < a.m_lo)
        return b.m_lo <= a.m_hi ? GREATER : LESS;
    if (a.m_lo == b.m_lo && a.m_hi == b.m_hi && a.m_hi == a.m_lo)
        return EQUAL;
    return COMPARISON_UNDETERMINED;
}

// The sign of an interval that does not contain 0 (inlined: hi < 0 gives -1, else lo > 0).
static int IntervalSign(const CIntegralInterval &interval)
{
    if (interval.m_hi >= 0.0)
        return interval.m_lo > 0.0;
    return -1;
}

static bool IsWithinExactGuard(double a, double b, double c, double d)
{
    return !(fabs(a) > c_rExactGuard || fabs(b) > c_rExactGuard || fabs(c) > c_rExactGuard || fabs(d) > c_rExactGuard);
}

static int SignOf(double value)
{
    if (value > 0.0)
        return 1;
    if (value >= 0.0)
        return 0;
    return -1;
}

// ---------------------------------------------------------------------------------------------------------------------
// CLineSegmentIntersection

// 0x7FF4E0CED30 RobustIntersections::CLineSegmentIntersection::CLineSegmentIntersection
CLineSegmentIntersection::CLineSegmentIntersection()
{
    Initialize();
}

// 0x7FF4E0D0F54 RobustIntersections::CLineSegmentIntersection::Initialize
void CLineSegmentIntersection::Initialize()
{
    m_kind = KIND_UNKNOWN;
    m_locCD = LOCATION_UNKNOWN;
    m_locAB = LOCATION_UNKNOWN;
}

// 0x7FF4E0CED48 RobustIntersections::CLineSegmentIntersection::Reset
void CLineSegmentIntersection::Reset()
{
    m_kind = KIND_UNKNOWN;
    m_locCD = LOCATION_UNKNOWN;
    m_locAB = LOCATION_UNKNOWN;
    m_fExact3 = false;
    m_fExact2 = false;
    m_fExact1 = false;
    m_sign3 = 0;
    m_sign2 = 0;
    m_sign1 = 0;
}

// 0x7FF4E0CED74 RobustIntersections::CLineSegmentIntersection::CompareDeterminantABDCandDeterminantACDC
// det1 against det2. Without exact doubles it compares dcX * (acY - abY) with dcY * (acX - abX), the difference.
COMPARISON CLineSegmentIntersection::CompareDeterminantABDCandDeterminantACDC()
{
    if (m_fExact1 && m_fExact2)
    {
        if (m_det2 > m_det1)
            return LESS;
        if (m_det1 > m_det2)
            return GREATER;
        return EQUAL;
    }

    double dcX = m_dcX;
    double dy = m_acY - m_abY;
    double dx = m_acX - m_abX;
    if (dcX == 0.0 && dx == 0.0)
        return EQUAL;
    if (dy == 0.0 && (m_dcY == 0.0 || dx == 0.0))
        return EQUAL;

    double p = dcX * dy;
    double q = m_dcY * dx;
    if (p >= 0.0 && q <= 0.0)
        return GREATER;
    if (p <= 0.0 && q >= 0.0)
        return LESS;
    if (p == q)
    {
        CZ64 zDcX(dcX), zDcY(m_dcY), zDx(dx), zDy(dy);
        CZ64 &right = zDcY.Multiply(zDx);
        CZ64 &left = zDcX.Multiply(zDy);
        return left.Compare(right);
    }
    return p > q ? GREATER : LESS;
}

// 0x7FF4E0CEDC4 RobustIntersections::CLineSegmentIntersection::CompareDeterminantABDCandDeterminantABAC
// det1 against det3: abX * (dcY - acY) against abY * (dcX - acX).
COMPARISON CLineSegmentIntersection::CompareDeterminantABDCandDeterminantABAC()
{
    if (m_fExact1 && m_fExact3)
    {
        if (m_det3 > m_det1)
            return LESS;
        if (m_det1 > m_det3)
            return GREATER;
        return EQUAL;
    }

    double abX = m_abX;
    double dy = m_dcY - m_acY;
    double dx = m_dcX - m_acX;
    if (abX == 0.0 && dx == 0.0)
        return EQUAL;
    if (dy == 0.0 && (m_abY == 0.0 || dx == 0.0))
        return EQUAL;

    double p = abX * dy;
    double q = m_abY * dx;
    if (p >= 0.0 && q <= 0.0)
        return GREATER;
    if (p <= 0.0 && q >= 0.0)
        return LESS;
    if (p == q)
    {
        CZ64 zAbX(abX), zAbY(m_abY), zDx(dx), zDy(dy);
        CZ64 &right = zAbY.Multiply(zDx);
        CZ64 &left = zAbX.Multiply(zDy);
        return left.Compare(right);
    }
    return p > q ? GREATER : LESS;
}

// 0x7FF4E0CF2C4 RobustIntersections::CLineSegmentIntersection::LocatePointRelativeToLine
// The side of the point relative to the directed line {x0, y0, x1, y1}: the sign of det(line, point - start).
SIGNINDICATOR CLineSegmentIntersection::LocatePointRelativeToLine(const double *const pPoint,
                                                                  const double *const prgLine)
{
    double dx = prgLine[2] - prgLine[0];
    double dy = prgLine[3] - prgLine[1];
    double ex = pPoint[0] - prgLine[0];
    double ey = pPoint[1] - prgLine[1];
    if (!IsWithinExactGuard(dx, dy, ex, ey))
        return ComputeDeterminantExactSign(dx, dy, ex, ey);
    return (SIGNINDICATOR)SignOf(ey * dx - ex * dy);
}

// 0x7FF4E0CF930 RobustIntersections::CLineSegmentIntersection::PairwiseIntersect
// Classifies AB against CD (each {x0, y0, x1, y1}) and stores the determinants for the later queries.
CLineSegmentIntersection::KIND CLineSegmentIntersection::PairwiseIntersect(const double *const prgAB,
                                                                           const double *const prgCD,
                                                                           LOCATION &locAB, LOCATION &locCD)
{
    Reset();
    locCD = LOCATION_UNKNOWN;
    locAB = LOCATION_UNKNOWN;

    const double ax0 = prgAB[0], ay0 = prgAB[1], ax1 = prgAB[2], ay1 = prgAB[3];
    const double cx0 = prgCD[0], cy0 = prgCD[1], cx1 = prgCD[2], cy1 = prgCD[3];
    int cmpDC, cmpAC;

    // Bounding boxes.
    {
        double minAX = ax1 > ax0 ? ax0 : ax1;
        double maxCX = cx0 > cx1 ? cx0 : cx1;
        if (minAX > maxCX)
            goto NoIntersection;
        double maxAX = ax0 > ax1 ? ax0 : ax1;
        double minCX = cx1 > cx0 ? cx0 : cx1;
        if (minCX > maxAX)
            goto NoIntersection;
        double minAY = ay1 > ay0 ? ay0 : ay1;
        double maxCY = cy0 <= cy1 ? cy1 : cy0;
        if (minAY > maxCY)
            goto NoIntersection;
        double maxAY = ay0 > ay1 ? ay0 : ay1;
        double minCY = cy1 > cy0 ? cy0 : cy1;
        if (minCY > maxAY)
            goto NoIntersection;
    }

    m_aY = ay0;
    m_abX = ax1 - ax0;
    m_abY = ay1 - ay0;
    m_dcX = cx0 - cx1;
    m_dcY = cy0 - cy1;
    m_acX = cx0 - ax0;
    m_acY = cy0 - ay0;
    m_aX = ax0;

    // det1 = det(AB, DC)
    m_fExact1 = IsWithinExactGuard(m_abX, m_abY, m_dcX, m_dcY);
    if (m_fExact1)
    {
        m_det1 = m_dcY * m_abX - m_dcX * m_abY;
        m_sign1 = SignOf(m_det1);
    }
    else
    {
        m_sign1 = ComputeDeterminantExactSign(m_abX, m_abY, m_dcX, m_dcY, &m_det1);
    }

    if (m_sign1 == 0)
    {
        // Parallel: collinear when C is on AB's line; then it depends on where C and D are along AB.
        m_fExact3 = IsWithinExactGuard(m_abX, m_abY, m_acX, m_acY);
        if (m_fExact3)
        {
            m_det3 = m_abX * m_acY - m_abY * m_acX;
            m_sign3 = SignOf(m_det3);
        }
        else
        {
            m_sign3 = ComputeDeterminantExactSign(m_abX, m_abY, m_acX, m_acY, &m_det3);
        }
        if (m_sign3 == 0)
        {
            REGION regionC = ComputeRegionWhenPointPIsOnAB(m_abX, m_abY, m_acX, m_acY);
            REGION regionD = ComputeRegionWhenPointPIsOnAB(m_abX, m_abY, cx1 - ax0, cy1 - ay0);
            if ((regionC != REGION_OPPOSITE || regionD != REGION_OPPOSITE)
                && (regionC != REGION_BEYOND || regionD != REGION_BEYOND))
            {
                m_kind = KIND_COLLINEAR;
                goto Done;
            }
        }
        goto NoIntersection;
    }

    // det2 = det(AC, DC): where the crossing is along AB.
    m_fExact2 = IsWithinExactGuard(m_acX, m_acY, m_dcX, m_dcY);
    if (m_fExact2)
    {
        m_det2 = m_acX * m_dcY - m_acY * m_dcX;
        m_sign2 = SignOf(m_det2);
    }
    else
    {
        m_sign2 = ComputeDeterminantExactSign(m_acX, m_acY, m_dcX, m_dcY, &m_det2);
    }
    if ((m_sign1 == -1 && m_sign2 == 1) || (m_sign1 == 1 && m_sign2 == -1))
        goto NoIntersection;
    cmpDC = CompareDeterminantABDCandDeterminantACDC();
    if (m_sign1 == 1)
        cmpDC = -cmpDC;
    if (cmpDC == 1)
        goto NoIntersection;

    // det3 = det(AB, AC): where the crossing is along CD.
    m_fExact3 = IsWithinExactGuard(m_abX, m_abY, m_acX, m_acY);
    if (m_fExact3)
    {
        m_det3 = m_abX * m_acY - m_abY * m_acX;
        m_sign3 = SignOf(m_det3);
    }
    else
    {
        m_sign3 = ComputeDeterminantExactSign(m_abX, m_abY, m_acX, m_acY, &m_det3);
    }
    if ((m_sign1 == -1 && m_sign3 == 1) || (m_sign1 == 1 && m_sign3 == -1))
        goto NoIntersection;
    cmpAC = CompareDeterminantABDCandDeterminantABAC();
    if (m_sign1 == 1)
        cmpAC = -cmpAC;
    if (cmpAC == 1)
        goto NoIntersection;

    m_kind = KIND_TRANSVERSE;
    m_locAB = m_sign2 ? (LOCATION)((cmpDC != -1) + 1) : LOCATION_START;
    m_locCD = m_sign3 ? (LOCATION)((cmpAC != -1) + 1) : LOCATION_START;
    goto Done;

NoIntersection:
    m_kind = KIND_NONE;
Done:
    locAB = m_locAB;
    locCD = m_locCD;
    return m_kind;
}

// 0x7FF4E16DEA4 RobustIntersections::CLineSegmentIntersection::ParameterAlongAB
// The crossing's parameter along AB in [0, 1], or -1 when there is no transverse crossing.
double CLineSegmentIntersection::ParameterAlongAB() const
{
    if (m_kind == KIND_TRANSVERSE && m_det1 != 0.0)
    {
        if (m_locAB == LOCATION_START)
            return 0.0;
        if (m_locAB == LOCATION_END)
            return 1.0;
        return ClampToZeroOne(m_det2 / m_det1);
    }
    return -1.0;
}

// 0x7FF4E16DF00 RobustIntersections::CLineSegmentIntersection::ParameterAlongCD
double CLineSegmentIntersection::ParameterAlongCD() const
{
    if (m_kind == KIND_TRANSVERSE && m_det1 != 0.0)
    {
        if (m_locCD == LOCATION_START)
            return 0.0;
        if (m_locCD == LOCATION_END)
            return 1.0;
        return ClampToZeroOne(m_det3 / m_det1);
    }
    return -1.0;
}

// 0x7FF4E16DF58 RobustIntersections::CLineSegmentIntersection::LocateTransverseIntersectionRelativeToLine
// The side of the crossing point relative to the directed line: from AB's end points when they agree, then from CD's,
// then by comparing the crossing's parameter along AB with the line's crossing of AB (intervals, then exact).
SIGNINDICATOR CLineSegmentIntersection::LocateTransverseIntersectionRelativeToLine(const double *const prgLine) const
{
    double lx = prgLine[2] - prgLine[0];
    double ly = prgLine[3] - prgLine[1];
    int signA = ComputeDeterminantExactSign(lx, ly, m_aX - prgLine[0], m_aY - prgLine[1]);
    int signB = ComputeDeterminantExactSign(lx, ly, m_aX - prgLine[0] + m_abX, m_aY - prgLine[1] + m_abY);
    if (signA == signB || signA == 0)
        return (SIGNINDICATOR)signB;
    if (signB == 0)
        return (SIGNINDICATOR)signA;

    int signC = ComputeDeterminantExactSign(lx, ly, m_aX - prgLine[0] + m_acX, m_aY - prgLine[1] + m_acY);
    int signD = ComputeDeterminantExactSign(lx, ly, m_aX - prgLine[0] + m_acX - m_dcX,
                                            m_acY - m_dcY + m_aY - prgLine[1]);
    if (signC == signD || signD == 0)
        return (SIGNINDICATOR)signC;
    if (signC == 0)
        return (SIGNINDICATOR)signD;

    // The crossing's parameter is det2 / det1; the line crosses AB at det(AB, line)... compared as cross products.
    int result;
    {
        CIntegralInterval det1(m_abX, m_abY, m_dcX, m_dcY);
        CIntegralInterval det2(m_acX, m_acY, m_dcX, m_dcY);
        CIntegralInterval abLine(m_abX, m_abY, lx, ly);
        CIntegralInterval startLine(prgLine[0] - m_aX, prgLine[1] - m_aY, lx, ly);
        int sign1 = IntervalSign(det1);
        int signAbLine = IntervalSign(abLine);
        if (sign1 != 0 && signAbLine != 0)
        {
            int cmp;
            if (sign1 * signAbLine == 1)
            {
                CIntegralInterval &p = det1.Multiply(startLine);
                CIntegralInterval &q = det2.Multiply(abLine);
                cmp = CompareIntervals(q, p);
            }
            else
            {
                CIntegralInterval &p = det2.Multiply(abLine);
                CIntegralInterval &q = det1.Multiply(startLine);
                cmp = CompareIntervals(q, p);
            }
            if (cmp != COMPARISON_UNDETERMINED)
            {
                result = cmp == 1 ? signB : 0;
                return (SIGNINDICATOR)(cmp == -1 ? signA : result);
            }
        }
    }

    {
        CZ192 det1(m_abX), abYDcX(m_abY), zDcX(m_dcX), zDcY(m_dcY);
        det1.Multiply(zDcY);
        abYDcX.Multiply(zDcX);
        det1.Subtract(abYDcX);
        CZ192 det2(m_acX), acYDcX(m_acY);
        det2.Multiply(zDcY);
        acYDcX.Multiply(zDcX);
        det2.Subtract(acYDcX);
        CZ192 abLine(m_abX), abYLx(m_abY), zLx(lx), zLy(ly);
        abLine.Multiply(zLy);
        abYLx.Multiply(zLx);
        abLine.Subtract(abYLx);
        CZ192 startLine(prgLine[0] - m_aX), startYLx(prgLine[1] - m_aY);
        startLine.Multiply(zLy);
        startYLx.Multiply(zLx);
        startLine.Subtract(startYLx);

        int cmp;
        if (det1.m_sign * abLine.m_sign == 1)
        {
            CZ192 &p = det1.Multiply(startLine);
            CZ192 &q = det2.Multiply(abLine);
            cmp = q.Compare(p);
        }
        else
        {
            CZ192 &p = det2.Multiply(abLine);
            CZ192 &q = det1.Multiply(startLine);
            cmp = q.Compare(p);
        }
        result = cmp == 1 ? signB : 0;
        return (SIGNINDICATOR)(cmp == -1 ? signA : result);
    }
}

// 0x7FF4E16E4CC RobustIntersections::CLineSegmentIntersection::YXSortTransverseIntersectionPair
// Orders two crossing points by y, then x.
COMPARISON CLineSegmentIntersection::YXSortTransverseIntersectionPair(const CLineSegmentIntersection &a,
                                                                      const CLineSegmentIntersection &b)
{
    double rgSpanA[2], rgSpanB[2];
    a.GetTransverseIntersectionYSpan(rgSpanA);
    b.GetTransverseIntersectionYSpan(rgSpanB);
    if (!(rgSpanB[0] <= rgSpanA[1]))
        return LESS;
    if (rgSpanA[0] > rgSpanB[1])
        return GREATER;

    if (a.m_kind == KIND_TRANSVERSE && a.m_locAB == LOCATION_INTERIOR && a.m_locCD == LOCATION_INTERIOR
        && b.m_kind == KIND_TRANSVERSE && b.m_locAB == LOCATION_INTERIOR && b.m_locCD == LOCATION_INTERIOR)
    {
        if (a.m_fExact2 && a.m_fExact1 && b.m_fExact2 && b.m_fExact1)
        {
            double loA, hiA, loB, hiB;
            a.ComputeIntersectionPointYCoordinateInterval(loA, hiA);
            b.ComputeIntersectionPointYCoordinateInterval(loB, hiB);
            if (loA > hiB)
                return GREATER;
            if (loB > hiA)
                return LESS;
        }
        int result = YXSortTransverseIntersectionPairUsingIntervalArithmetic(a, b);
        if (result != COMPARISON_UNDETERMINED)
            return (COMPARISON)result;
        return YXSortTransverseIntersectionPairUsingExactArithmetic(a, b);
    }
    return YXSortSpecificPosition(a, b);
}

// 0x7FF4E16E600 RobustIntersections::CLineSegmentIntersection::YXSortTransverseIntersectionAndPoint
// Orders a crossing point against a point by y, then x.
COMPARISON CLineSegmentIntersection::YXSortTransverseIntersectionAndPoint(const CLineSegmentIntersection &a,
                                                                          const double *const pPoint)
{
    bool fXOnly = false;
    double rgSpan[2];
    a.GetTransverseIntersectionYSpan(rgSpan);
    double y = pPoint[1];
    if (rgSpan[0] > y)
        return GREATER;
    if (y > rgSpan[1])
        return LESS;

    if (a.m_fExact2 && a.m_fExact1)
    {
        // y of the crossing is aY + abY * det2 / det1: compare abY * det2 with (y - aY) * det1.
        double dy = y - a.m_aY;
        double p = a.m_abY * a.m_det2;
        double q = a.m_det1 * dy;
        if (p != q)
        {
            if (a.m_sign1 == 1)
                return p > q ? GREATER : LESS;
            return p > q ? LESS : GREATER;
        }
        if (IsWithinExactGuard(a.m_det2, a.m_abY, a.m_det1, dy))
        {
            fXOnly = true;
            double dx = pPoint[0] - a.m_aX;
            p = a.m_abX * a.m_det2;
            q = dx * a.m_det1;
            if (p != q)
            {
                if (a.m_sign1 == 1)
                    return p > q ? GREATER : LESS;
                return p > q ? LESS : GREATER;
            }
            if (!(fabs(a.m_abX) > c_rExactGuard) && !(fabs(dx) > c_rExactGuard))
                return EQUAL;
        }
    }

    int result = YXSortTransverseIntersectionAndPointUsingIntervalArithmetic(a, pPoint, fXOnly);
    if (result != COMPARISON_UNDETERMINED)
        return (COMPARISON)result;
    return YXSortTransverseIntersectionAndPointUsingExactArithmetic(a, pPoint, fXOnly);
}

// 0x7FF4E16E778 RobustIntersections::CLineSegmentIntersection::ComputeIntersectionPointYCoordinateInterval
// Bounds of the crossing's y, aY + abY * |det2 / det1|, each step widened by one ulp.
void CLineSegmentIntersection::ComputeIntersectionPointYCoordinateInterval(double &lo, double &hi) const
{
    double ratio = fabs(m_det2 / m_det1);
    double ratioLo = NextDown(ratio);
    lo = ratioLo;
    double ratioHi = NextUp(ratio);
    hi = ratioHi;

    double abY = m_abY;
    if (abY > 0.0)
    {
        lo = NextDown(m_aY + NextDown(abY * ratioLo));
        hi = NextUp(m_aY + NextUp(abY * ratioHi));
    }
    else if (abY == 0.0)
    {
        lo = m_aY;
        hi = m_aY;
    }
    else
    {
        lo = NextDown(m_aY + NextDown(abY * ratioHi));
        hi = NextUp(m_aY + NextUp(abY * ratioLo));
    }
}

// 0x7FF4E16E9A8 RobustIntersections::CLineSegmentIntersection::ComputeRegionWhenPointPIsOnAB
// Where (x, y) is along the reference vector (both on the same line through the origin), by x unless refX is 0.
CLineSegmentIntersection::REGION CLineSegmentIntersection::ComputeRegionWhenPointPIsOnAB(double refX, double refY,
                                                                                        double x, double y)
{
    double ref = refX, value = x;
    if (refX == 0.0)
    {
        ref = refY;
        value = y;
    }

    bool fBeyond;
    if (ref > 0.0)
    {
        if (0.0 > value)
            return REGION_OPPOSITE;
        if (value == 0.0)
            return REGION_ORIGIN;
        fBeyond = ref <= value;
    }
    else
    {
        if (value > 0.0)
            return REGION_OPPOSITE;
        if (value == 0.0)
            return REGION_ORIGIN;
        fBeyond = value <= ref;
    }
    if (!fBeyond)
        return REGION_INSIDE;
    return value == ref ? REGION_END : REGION_BEYOND;
}

// 0x7FF4E16EA40 RobustIntersections::CLineSegmentIntersection::YXSortTransverseIntersectionPairUsingIntervalArithmetic
// The crossings' coordinates scaled by D = det1a * det1b: aY * D + abY * det2a * det1b, and the same for b.
COMPARISON CLineSegmentIntersection::YXSortTransverseIntersectionPairUsingIntervalArithmetic(
    const CLineSegmentIntersection &a, const CLineSegmentIntersection &b)
{
    CIntegralInterval d(a.m_abX, a.m_abY, a.m_dcX, a.m_dcY);
    CIntegralInterval det2A(a.m_acX, a.m_acY, a.m_dcX, a.m_dcY);
    CIntegralInterval abYA(a.m_abY);
    CIntegralInterval det1B(b.m_abX, b.m_abY, b.m_dcX, b.m_dcY);
    CIntegralInterval det2B(b.m_acX, b.m_acY, b.m_dcX, b.m_dcY);
    CIntegralInterval abYB(b.m_abY);
    det2A.Multiply(det1B);      // det2a * det1b
    det2B.Multiply(d);          // det2b * det1a
    d.Multiply(det1B);          // D
    if (d.m_hi >= 0.0 && d.m_lo <= 0.0)
        return (COMPARISON)COMPARISON_UNDETERMINED;

    CIntegralInterval yA(a.m_aY), yB(b.m_aY);
    CIntegralInterval &termA = abYA.Multiply(det2A);
    yA.Multiply(d).Add(termA);
    CIntegralInterval &termB = abYB.Multiply(det2B);
    yB.Multiply(d).Add(termB);

    // With D negative the scaled coordinates are mirrored.
    bool fPositive = d.m_hi >= 0.0;
    int result = fPositive ? CompareIntervals(yA, yB) : CompareIntervals(yB, yA);
    if (result != EQUAL)
        return (COMPARISON)result;

    CIntegralInterval abXA(a.m_abX), xA(a.m_aX), abXB(b.m_abX), xB(b.m_aX);
    CIntegralInterval &termXA = abXA.Multiply(det2A);
    xA.Multiply(d).Add(termXA);
    CIntegralInterval &termXB = abXB.Multiply(det2B);
    xB.Multiply(d).Add(termXB);
    return (COMPARISON)(fPositive ? CompareIntervals(xA, xB) : CompareIntervals(xB, xA));
}

// 0x7FF4E16EEDC RobustIntersections::CLineSegmentIntersection::YXSortTransverseIntersectionPairUsingExactArithmetic
COMPARISON CLineSegmentIntersection::YXSortTransverseIntersectionPairUsingExactArithmetic(
    const CLineSegmentIntersection &a, const CLineSegmentIntersection &b)
{
    CZ192 d(a.m_abX), abYDcXA(a.m_abY), abYA(a.m_abY), dcXA(a.m_dcX), dcYA(a.m_dcY), det2A(a.m_acX), acYA(a.m_acY);
    CZ192 det1B(b.m_abX), abYDcXB(b.m_abY), abYB(b.m_abY), dcXB(b.m_dcX), dcYB(b.m_dcY), det2B(b.m_acX),
        acYB(b.m_acY);
    CZ192 yA(a.m_aY), yB(b.m_aY);

    d.Multiply(dcYA);
    abYDcXA.Multiply(dcXA);
    d.Subtract(abYDcXA);            // det1a
    det2A.Multiply(dcYA);
    acYA.Multiply(dcXA);
    det2A.Subtract(acYA);           // det2a
    det1B.Multiply(dcYB);
    abYDcXB.Multiply(dcXB);
    det1B.Subtract(abYDcXB);        // det1b
    det2B.Multiply(dcYB);
    acYB.Multiply(dcXB);
    det2B.Subtract(acYB);           // det2b

    det2A.Multiply(det1B);          // det2a * det1b
    det2B.Multiply(d);              // det2b * det1a
    d.Multiply(det1B);              // D

    CZ192 &termA = abYA.Multiply(det2A);
    yA.Multiply(d).Add(termA);
    CZ192 &termB = abYB.Multiply(det2B);
    yB.Multiply(d).Add(termB);

    COMPARISON result;
    if (d.m_sign == -1)
    {
        result = yB.Compare(yA);
        if (result)
            return result;
        CZ192 abXA(a.m_abX), xA(a.m_aX), abXB(b.m_abX), xB(b.m_aX);
        CZ192 &termXA = abXA.Multiply(det2A);
        xA.Multiply(d).Add(termXA);
        CZ192 &termXB = abXB.Multiply(det2B);
        xB.Multiply(d).Add(termXB);
        return xB.Compare(xA);
    }

    result = yA.Compare(yB);
    if (result)
        return result;
    CZ192 abXA(a.m_abX), xA(a.m_aX), abXB(b.m_abX), xB(b.m_aX);
    CZ192 &termXA = abXA.Multiply(det2A);
    xA.Multiply(d).Add(termXA);
    CZ192 &termXB = abXB.Multiply(det2B);
    xB.Multiply(d).Add(termXB);
    return xA.Compare(xB);
}

// 0x7FF4E16F380 RobustIntersections::CLineSegmentIntersection::GetTransverseIntersectionYSpan
// The overlap of the two segments' y ranges: {min, max} with min = max(minY(AB), minY(CD)), max = min(maxY(AB), maxY(CD)).
void CLineSegmentIntersection::GetTransverseIntersectionYSpan(double *const prgSpan) const
{
    double aY = m_aY;
    double cY = aY + m_acY;
    double bY = aY + m_abY;
    double dY = cY - m_dcY;

    double minCD = dY <= cY ? cY - m_dcY : aY + m_acY;
    double minAB = bY <= aY ? m_aY + m_abY : m_aY;
    if (minAB <= minCD)
        minAB = minCD;
    prgSpan[0] = minAB;

    if (cY <= dY)
        cY = dY;
    if (aY <= bY)
        aY = bY;
    if (cY <= aY)
        aY = cY;
    prgSpan[1] = aY;
}

// 0x7FF4E16F3F8 RobustIntersections::CLineSegmentIntersection::GetTransverseIntersectionWhenNotOnOpenSegments
// The crossing when it is an end point of AB or of CD (the coordinates are then exact).
bool CLineSegmentIntersection::GetTransverseIntersectionWhenNotOnOpenSegments(double *const pPoint) const
{
    if (m_kind != KIND_TRANSVERSE)
        return false;

    if (m_locAB == LOCATION_START)
    {
        pPoint[0] = m_aX;
        pPoint[1] = m_aY;
        return true;
    }

    double x, y;
    if (m_locAB == LOCATION_END)
    {
        x = m_aX + m_abX;
        y = m_aY + m_abY;
    }
    else if (m_locCD == LOCATION_START)
    {
        x = m_aX + m_acX;
        y = m_aY + m_acY;
    }
    else if (m_locCD == LOCATION_END)
    {
        x = m_aX + m_acX - m_dcX;
        y = m_aY + m_acY - m_dcY;
    }
    else
    {
        return false;
    }
    pPoint[0] = x;
    pPoint[1] = y;
    return true;
}

// 0x7FF4E16F4A0 RobustIntersections::CLineSegmentIntersection::YXSortSpecificPosition
// For crossings at an end point: compares the exact points, or one exact point against the other crossing.
COMPARISON CLineSegmentIntersection::YXSortSpecificPosition(const CLineSegmentIntersection &a,
                                                            const CLineSegmentIntersection &b)
{
    if (a.m_kind == KIND_TRANSVERSE && b.m_kind == KIND_TRANSVERSE)
    {
        double rgPointA[2], rgPointB[2];
        if (a.GetTransverseIntersectionWhenNotOnOpenSegments(rgPointA))
        {
            if (b.GetTransverseIntersectionWhenNotOnOpenSegments(rgPointB))
                return YXComparePoints(rgPointA[0], rgPointA[1], rgPointB[0], rgPointB[1]);
            return (COMPARISON)-(int)YXSortTransverseIntersectionAndPoint(b, rgPointA);
        }
        if (b.GetTransverseIntersectionWhenNotOnOpenSegments(rgPointB))
            return YXSortTransverseIntersectionAndPoint(a, rgPointB);
    }
    return (COMPARISON)COMPARISON_UNDETERMINED;
}

// 0x7FF4E16F534 RobustIntersections::CLineSegmentIntersection::YXSortTransverseIntersectionAndPointUsingIntervalArithmetic
// y first (unless fXOnly): abY * det2 against (y - aY) * det1, mirrored when det1 is negative; then x.
COMPARISON CLineSegmentIntersection::YXSortTransverseIntersectionAndPointUsingIntervalArithmetic(
    const CLineSegmentIntersection &a, const double *const pPoint, bool fXOnly)
{
    int result = COMPARISON_UNDETERMINED;
    CIntegralInterval det1(a.m_abX, a.m_abY, a.m_dcX, a.m_dcY);
    double det1Lo = det1.m_lo;
    if (!(det1.m_hi < 0.0 || det1.m_lo > 0.0))
        return (COMPARISON)result;

    CIntegralInterval det2(a.m_acX, a.m_acY, a.m_dcX, a.m_dcY);
    if (!fXOnly)
    {
        CIntegralInterval scaledY(pPoint[1] - a.m_aY), term(a.m_abY);
        scaledY.Multiply(det1);
        term.Multiply(det2);
        result = CompareIntervals(term, scaledY);
        if ((result == -1 || result == 1) && det1.m_hi < 0.0)
            result = result == -1 ? 1 : -1;
        if (result != EQUAL)
            return (COMPARISON)result;
    }

    CIntegralInterval scaledX(pPoint[0] - a.m_aX), term(a.m_abX);
    scaledX.Multiply(det1);
    term.Multiply(det2);
    if (det1.m_hi < 0.0 || det1Lo <= 0.0)
        return (COMPARISON)CompareIntervals(scaledX, term);
    return (COMPARISON)CompareIntervals(term, scaledX);
}

// 0x7FF4E16F7B4 RobustIntersections::CLineSegmentIntersection::YXSortTransverseIntersectionAndPointUsingExactArithmetic
COMPARISON CLineSegmentIntersection::YXSortTransverseIntersectionAndPointUsingExactArithmetic(
    const CLineSegmentIntersection &a, const double *const pPoint, bool fXOnly)
{
    CZ192 det1(a.m_abX), abYDcX(a.m_abY), dcX(a.m_dcX), dcY(a.m_dcY), det2(a.m_acX), acYDcX(a.m_acY);
    det1.Multiply(dcY);
    abYDcX.Multiply(dcX);
    det1.Subtract(abYDcX);
    det2.Multiply(dcY);
    acYDcX.Multiply(dcX);
    det2.Subtract(acYDcX);

    if (!fXOnly)
    {
        CZ192 scaledY(pPoint[1] - a.m_aY), term(a.m_abY);
        scaledY.Multiply(det1);
        term.Multiply(det2);
        int result = term.Compare(scaledY);
        if (result != EQUAL)
        {
            if (det1.m_sign != 1)
                result = result == -1 ? 1 : -1;
            if (result != COMPARISON_UNDETERMINED)
                return (COMPARISON)result;
        }
    }

    CZ192 scaledX(pPoint[0] - a.m_aX), term(a.m_abX);
    scaledX.Multiply(det1);
    term.Multiply(det2);
    if (det1.m_sign == 1)
        return term.Compare(scaledX);
    return scaledX.Compare(term);
}

// 0x7FF4E16F9C8 RobustIntersections::CLineSegmentIntersection::SortTransverseIntersectionsAlongCommonLineSegment
// Two crossings on the same segment, ordered by their parameter along it (b is seen from its CD side for pairings 1
// and 2).
COMPARISON CLineSegmentIntersection::SortTransverseIntersectionsAlongCommonLineSegment(
    const CLineSegmentIntersection &a, const CLineSegmentIntersection &b, PAIRING pairing)
{
    CLineSegmentIntersection swapped;
    switch (pairing)
    {
    case PAIRING_AB_AB:
        return LambdaABSortTransverseIntersectionPair(a, b);
    case PAIRING_AB_CD:
        swapped.SetToSwappedTransverseIntersection(b);
        return LambdaABSortTransverseIntersectionPair(a, swapped);
    case PAIRING_CD_AB:
        swapped.SetToSwappedTransverseIntersection(b);
        return LambdaCDSortTransverseIntersectionPair(a, swapped);
    case PAIRING_CD_CD:
        return LambdaCDSortTransverseIntersectionPair(a, b);
    }
    return (COMPARISON)COMPARISON_UNDETERMINED;
}

// 0x7FF4E16FA4C RobustIntersections::CLineSegmentIntersection::LambdaABSortTransverseIntersectionPair
// The parameters along AB: |det2a / det1a| against |det2b / det1b|.
COMPARISON CLineSegmentIntersection::LambdaABSortTransverseIntersectionPair(const CLineSegmentIntersection &a,
                                                                            const CLineSegmentIntersection &b)
{
    if (a.m_locAB == LOCATION_START)
        return (COMPARISON)-(b.m_locAB != LOCATION_START);
    if (a.m_locAB == LOCATION_END)
        return (COMPARISON)(b.m_locAB != LOCATION_END);
    if (b.m_locAB == LOCATION_START)
        return GREATER;
    if (b.m_locAB == LOCATION_END)
        return LESS;

    if (a.m_fExact1 && a.m_fExact2 && b.m_fExact1 && b.m_fExact2)
    {
        double det1B = fabs(b.m_det1), det2B = fabs(b.m_det2);
        double det2A = fabs(a.m_det2), det1A = fabs(a.m_det1);
        double p = det1B * det2A;
        double q = det2B * det1A;
        if ((det2A >= c_rExactGuard || det1A >= c_rExactGuard || det2B >= c_rExactGuard || det1B >= c_rExactGuard)
            && p == q)
        {
            CZ128 zDet2A(det2A), zDet1A(det1A), zDet2B(det2B), zDet1B(det1B);
            CZ128 &right = zDet2B.Multiply(zDet1A);
            CZ128 &left = zDet2A.Multiply(zDet1B);
            return left.Compare(right);
        }
        if (p > q)
            return GREATER;
        if (q <= p)
            return EQUAL;
        return LESS;
    }

    int result = LambdaABSortTransverseIntersectionPairUsingIntervalArithmetic(a, b);
    if (result == COMPARISON_UNDETERMINED)
        result = LambdaABSortTransverseIntersectionPairUsingExactArithmetic(a, b);
    return (COMPARISON)result;
}

// 0x7FF4E16FC00 RobustIntersections::CLineSegmentIntersection::LambdaCDSortTransverseIntersectionPair
// The parameters along CD: |det3a / det1a| against |det3b / det1b|.
COMPARISON CLineSegmentIntersection::LambdaCDSortTransverseIntersectionPair(const CLineSegmentIntersection &a,
                                                                            const CLineSegmentIntersection &b)
{
    if (a.m_locCD == LOCATION_START)
        return (COMPARISON)-(b.m_locCD != LOCATION_START);
    if (a.m_locCD == LOCATION_END)
        return (COMPARISON)(b.m_locCD != LOCATION_END);
    if (b.m_locCD == LOCATION_START)
        return GREATER;
    if (b.m_locCD == LOCATION_END)
        return LESS;

    if (a.m_fExact1 && a.m_fExact3 && b.m_fExact1 && b.m_fExact3)
    {
        double det1B = fabs(b.m_det1), det3B = fabs(b.m_det3);
        double det3A = fabs(a.m_det3), det1A = fabs(a.m_det1);
        double p = det1B * det3A;
        double q = det3B * det1A;
        if ((det3A >= c_rExactGuard || det1A >= c_rExactGuard || det3B >= c_rExactGuard || det1B >= c_rExactGuard)
            && p == q)
        {
            CZ128 zDet3A(det3A), zDet1A(det1A), zDet3B(det3B), zDet1B(det1B);
            CZ128 &right = zDet3B.Multiply(zDet1A);
            CZ128 &left = zDet3A.Multiply(zDet1B);
            return left.Compare(right);
        }
        if (p > q)
            return GREATER;
        if (q <= p)
            return EQUAL;
        return LESS;
    }

    int result = LambdaCDSortTransverseIntersectionPairUsingIntervalArithmetic(a, b);
    if (result == COMPARISON_UNDETERMINED)
        result = LambdaCDSortTransverseIntersectionPairUsingExactArithmetic(a, b);
    return (COMPARISON)result;
}

// Shared by the two interval comparators: det2a * det1b against det2b * det1a, negated when det1a and det1b have
// different signs. The original negates an undetermined result too (giving -255, which its callers treat as
// decided); kept.
static COMPARISON LambdaSortUsingIntervals(CIntegralInterval &numA, const CIntegralInterval &det1A,
                                           CIntegralInterval &numB, const CIntegralInterval &det1B)
{
    int result = COMPARISON_UNDETERMINED;
    if ((det1A.m_hi < 0.0 || det1A.m_lo > 0.0) && (det1B.m_hi < 0.0 || det1B.m_lo > 0.0))
    {
        CIntegralInterval &p = numB.Multiply(det1A);
        CIntegralInterval &q = numA.Multiply(det1B);
        result = CompareIntervals(q, p);
        if (IntervalSign(det1A) * IntervalSign(det1B) == -1)
            return (COMPARISON)-result;
    }
    return (COMPARISON)result;
}

// 0x7FF4E16FDB4 RobustIntersections::CLineSegmentIntersection::LambdaABSortTransverseIntersectionPairUsingIntervalArithmetic
COMPARISON CLineSegmentIntersection::LambdaABSortTransverseIntersectionPairUsingIntervalArithmetic(
    const CLineSegmentIntersection &a, const CLineSegmentIntersection &b)
{
    CIntegralInterval det2A(a.m_acX, a.m_acY, a.m_dcX, a.m_dcY);
    CIntegralInterval det1A(a.m_abX, a.m_abY, a.m_dcX, a.m_dcY);
    CIntegralInterval det2B(b.m_acX, b.m_acY, b.m_dcX, b.m_dcY);
    CIntegralInterval det1B(b.m_abX, b.m_abY, b.m_dcX, b.m_dcY);
    return LambdaSortUsingIntervals(det2A, det1A, det2B, det1B);
}

// 0x7FF4E170230 RobustIntersections::CLineSegmentIntersection::LambdaCDSortTransverseIntersectionPairUsingIntervalArithmetic
COMPARISON CLineSegmentIntersection::LambdaCDSortTransverseIntersectionPairUsingIntervalArithmetic(
    const CLineSegmentIntersection &a, const CLineSegmentIntersection &b)
{
    CIntegralInterval det3A(a.m_abX, a.m_abY, a.m_acX, a.m_acY);
    CIntegralInterval det1A(a.m_abX, a.m_abY, a.m_dcX, a.m_dcY);
    CIntegralInterval det3B(b.m_abX, b.m_abY, b.m_acX, b.m_acY);
    CIntegralInterval det1B(b.m_abX, b.m_abY, b.m_dcX, b.m_dcY);
    return LambdaSortUsingIntervals(det3A, det1A, det3B, det1B);
}

// 0x7FF4E16FF6C RobustIntersections::CLineSegmentIntersection::LambdaABSortTransverseIntersectionPairUsingExactArithmetic
// With absolute values: decided by the magnitudes alone when they order oppositely, else det2a*det1b vs det1a*det2b.
COMPARISON CLineSegmentIntersection::LambdaABSortTransverseIntersectionPairUsingExactArithmetic(
    const CLineSegmentIntersection &a, const CLineSegmentIntersection &b)
{
    CZ192 det1A(a.m_abX), abYA(a.m_abY), dcXA(a.m_dcX), dcYA(a.m_dcY), det2A(a.m_acX), acYA(a.m_acY);
    CZ192 det1B(b.m_abX), abYB(b.m_abY), dcXB(b.m_dcX), dcYB(b.m_dcY), det2B(b.m_acX), acYB(b.m_acY);

    CZ192 &abYDcXA = abYA.Multiply(dcXA);
    det1A.Multiply(dcYA).Subtract(abYDcXA);
    if (det1A.m_sign == -1)
        det1A.m_sign = 1;
    CZ192 &acYDcXA = acYA.Multiply(dcXA);
    det2A.Multiply(dcYA).Subtract(acYDcXA);
    if (det2A.m_sign == -1)
        det2A.m_sign = 1;
    CZ192 &abYDcXB = abYB.Multiply(dcXB);
    det1B.Multiply(dcYB).Subtract(abYDcXB);
    if (det1B.m_sign == -1)
        det1B.m_sign = 1;
    CZ192 &acYDcXB = acYB.Multiply(dcXB);
    det2B.Multiply(dcYB).Subtract(acYDcXB);
    if (det2B.m_sign == -1)
        det2B.m_sign = 1;

    if (det1A.Compare(det1B) == LESS && det2A.Compare(det2B) == GREATER)
        return GREATER;
    if (det1A.Compare(det1B) == GREATER && det2A.Compare(det2B) == LESS)
        return LESS;
    CZ192 &q = det1A.Multiply(det2B);
    CZ192 &p = det2A.Multiply(det1B);
    return p.Compare(q);
}

// 0x7FF4E1703F0 RobustIntersections::CLineSegmentIntersection::LambdaCDSortTransverseIntersectionPairUsingExactArithmetic
COMPARISON CLineSegmentIntersection::LambdaCDSortTransverseIntersectionPairUsingExactArithmetic(
    const CLineSegmentIntersection &a, const CLineSegmentIntersection &b)
{
    CZ192 abXA(a.m_abX), abYA(a.m_abY), acXA(a.m_acX), det3A(a.m_acY), dcXA(a.m_dcX), det1A(a.m_dcY);
    CZ192 abXB(b.m_abX), abYB(b.m_abY), acXB(b.m_acX), det3B(b.m_acY), dcXB(b.m_dcX), det1B(b.m_dcY);

    CZ192 &acXAbYA = acXA.Multiply(abYA);
    det3A.Multiply(abXA).Subtract(acXAbYA);     // abX * acY - abY * acX
    CZ192 &dcXAbYA = dcXA.Multiply(abYA);
    det1A.Multiply(abXA).Subtract(dcXAbYA);     // abX * dcY - abY * dcX
    CZ192 &acXAbYB = acXB.Multiply(abYB);
    det3B.Multiply(abXB).Subtract(acXAbYB);
    CZ192 &dcXAbYB = dcXB.Multiply(abYB);
    det1B.Multiply(abXB).Subtract(dcXAbYB);

    if (det1A.m_sign * det1B.m_sign == -1)
    {
        CZ192 &q = det3B.Multiply(det1A);
        CZ192 &p = det3A.Multiply(det1B);
        return (COMPARISON)-(int)p.Compare(q);
    }
    CZ192 &q = det3B.Multiply(det1A);
    CZ192 &p = det3A.Multiply(det1B);
    return p.Compare(q);
}

// 0x7FF4E170630 RobustIntersections::CLineSegmentIntersection::SetToSwappedTransverseIntersection
// The same crossing with the segments exchanged: CD becomes AB (both directions reversed), C the start point.
void CLineSegmentIntersection::SetToSwappedTransverseIntersection(const CLineSegmentIntersection &other)
{
    m_abX = -other.m_dcX;
    m_abY = -other.m_dcY;
    m_dcX = -other.m_abX;
    m_dcY = -other.m_abY;
    m_acX = -other.m_acX;
    m_acY = -other.m_acY;
    m_aX = other.m_aX + other.m_acX;
    m_aY = other.m_aY + other.m_acY;
    m_det1 = -other.m_det1;
    m_det2 = -other.m_det3;
    m_det3 = -other.m_det2;
    m_sign1 = -other.m_sign1;
    m_sign2 = -other.m_sign3;
    m_sign3 = -other.m_sign2;
    m_fExact1 = other.m_fExact1;
    m_fExact2 = other.m_fExact3;
    m_fExact3 = other.m_fExact2;
    m_kind = other.m_kind;
    m_locAB = other.m_locCD;
    m_locCD = other.m_locAB;
}

} // namespace RobustIntersections

using namespace RobustIntersections;

// 0x7FF4E16DC30 ComputeDeterminantExactSign
// Also stores the double a*d - b*c. Equal products beyond 2^53 are compared exactly.
SIGNINDICATOR ComputeDeterminantExactSign(double a, double b, double c, double d, double *pDet)
{
    double p = a * d;
    double q = b * c;
    *pDet = p - q;
    if (p == q && c_rIntegerLimit < fabs(p))
    {
        CZ64 zA(a), zB(b), zC(c), zD(d);
        CZ64 &left = zA.Multiply(zD);
        CZ64 &right = zB.Multiply(zC);
        return (SIGNINDICATOR)left.Compare(right);
    }
    if (!(p <= q))
        return SIGN_POSITIVE;
    if (q <= p)
        return SIGN_ZERO;
    return SIGN_NEGATIVE;
}

// 0x7FF4E16DD4C ComputeDeterminantExactSign
SIGNINDICATOR ComputeDeterminantExactSign(double a, double b, double c, double d)
{
    double p = a * d;
    if (p == b * c)
    {
        if (c_rIntegerLimit < fabs(p))
        {
            CZ128 zA(a), zB(b), zC(c), zD(d);
            CZ128 &left = zA.Multiply(zD);
            CZ128 &right = zB.Multiply(zC);
            return (SIGNINDICATOR)left.Compare(right);
        }
        return SIGN_ZERO;
    }
    if (p <= b * c)
        return SIGN_NEGATIVE;
    return SIGN_POSITIVE;
}
