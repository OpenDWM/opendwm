// docs/CHwLinearGradientBrushPoolManager.md

#include "CHwLinearGradientBrushPoolManager.h"
#include "CHwLinearGradientBrush.h"
#include "Instrumentation.h"

// 0x7FF4E15CBA8 CHwLinearGradientBrushPoolManager::CreateHwBrush
HRESULT CHwLinearGradientBrushPoolManager::CreateHwBrush(CMILBrush *pBrush, const CHwBrushContext &context,
                                                         CHwBrush **const ppHwBrush)
{
    HRESULT hr;
    *ppHwBrush = nullptr;
    CHwLinearGradientBrush *pNew = HeapNew<CHwLinearGradientBrush>(static_cast<IMILPoolManager *>(this), m_pDevice);
    if (!pNew)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 520);
        return hr;
    }
    hr = pNew->SetBrushAndContext(pBrush, context);
    if (SUCCEEDED(hr))
    {
        AddToList(pNew);
        *ppHwBrush = static_cast<CHwBrush *>(pNew);
        (*ppHwBrush)->AddRef();
    }
    else
    {
        DoStackCapture(hr, 526);
        delete static_cast<CMILPoolResource *>(pNew);
    }
    return hr;
}
