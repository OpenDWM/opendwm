// docs/CCompactFigure.md: the base of the fixed-size figures.

#include "CCompactFigure.h"
#include "Instrumentation.h"
#include "MilMath.h"

// 0x7FF4E0BC74C CCompactFigure::ComputeBoundsOfPoints
// Specialized in the binary for 4 points. A NaN coordinate makes the bounds four NaNs.
void CCompactFigure::ComputeBoundsOfPoints(const MilPoint2F *prgPoints, UINT cPoints, MilRectF &rc)
{
    float minX = prgPoints[0].X, maxX = prgPoints[0].X;
    float minY = prgPoints[0].Y, maxY = prgPoints[0].Y;
    bool fNaN = _isnan(maxX) != 0;
    fNaN = (_isnan(prgPoints[0].Y) != 0) || fNaN;
    for (UINT i = 1; i < cPoints; i++)
    {
        float x = prgPoints[i].X;
        if (minX > x)
            minX = x;
        else if (x > maxX)
            maxX = x;
        float y = prgPoints[i].Y;
        if (minY > y)
            minY = y;
        else if (y > maxY)
            maxY = y;
        fNaN = (_isnan(x) != 0) || fNaN;
        fNaN = (_isnan(prgPoints[i].Y) != 0) || fNaN;
    }
    if (fNaN)
    {
        float rNaN = GetFloatQNaN();
        rc.bottom = rNaN;
        rc.top = rNaN;
        rc.right = rNaN;
        rc.left = rNaN;
    }
    else
    {
        rc.left = minX;
        rc.top = minY;
        rc.right = maxX;
        rc.bottom = maxY;
    }
}
