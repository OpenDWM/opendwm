// docs/CMilGradientBrushDuce.md

#include "CMilGradientBrushDuce.h"

// 0x7FF4E153CF4 CMilGradientBrushDuce::GetSolidColorRealization
// A gradient with a single stop is that stop's colour.
HRESULT CMilGradientBrushDuce::GetSolidColorRealization(CGradientColorData *pColorData, CMILBrushSolid *pSolid)
{
    static_cast<IMILBrushSolid *>(pSolid)->SetColor(pColorData->GetColorsPtr());
    return S_OK;
}
