// docs/CMilCameraDuce.md

#include "CMilCameraDuce.h"
#include "CMilTransform3DDuce.h"
#include "MilMath.h"

// 0x7FF4E0E8F30 CMilCameraDuce::PrependInverseTransform
// *pMatrix = inverse(transform) * *pMatrix; a singular transform gives the zero matrix.
HRESULT CMilCameraDuce::PrependInverseTransform(CMilTransform3DDuce *pTransform, CMILMatrix *pMatrix)
{
    HRESULT hr = S_OK;
    if (pTransform)
    {
        CMILMatrix m;
        hr = pTransform->GetRealization(&m);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 51);
        }
        else if (D2DMatrixInverse(&m, nullptr, &m))
        {
            D2DMatrixMultiply(pMatrix, &m, pMatrix);
        }
        else
        {
            memset(pMatrix, 0, sizeof(*pMatrix));
        }
    }
    return hr;
}
