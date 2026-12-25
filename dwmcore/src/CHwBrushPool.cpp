// docs/CHwBrushPool.md

#include "CHwBrushPool.h"
#include "CHwBitmapBrush.h"
#include "CHwLinearGradientBrushPoolManager.h"
#include "CHwSolidBrush.h"
#include "CMILBrushSolid.h"
#include "Instrumentation.h"

// 0x7FF4E104548 CHwBrushPool::CHwBrushPool
CHwBrushPool::CHwBrushPool() : m_pSolidBrush(nullptr), m_pLinearGradientPool(nullptr), m_pBitmapBrush(nullptr)
{
}

// 0x7FF4E118250 CHwBrushPool::~CHwBrushPool
CHwBrushPool::~CHwBrushPool()
{
    if (m_pSolidBrush)
        delete static_cast<CMILRefCountBase *>(m_pSolidBrush);
    if (m_pLinearGradientPool)
        m_pLinearGradientPool->Release();
    if (m_pBitmapBrush)
        delete m_pBitmapBrush;
}

// 0x7FF4E104DA4 CHwBrushPool::Init
HRESULT CHwBrushPool::Init(CD3DDeviceLevel1 *pDevice)
{
    UINT line;
    m_pSolidBrush = HeapNew<CHwSolidBrush>(pDevice);
    if (!m_pSolidBrush)
    {
        line = 612;
        goto OutOfMemory;
    }
    m_pLinearGradientPool = HeapNew<CHwLinearGradientBrushPoolManager>(pDevice);
    if (!m_pLinearGradientPool)
    {
        line = 615;
        goto OutOfMemory;
    }
    m_pBitmapBrush = HeapNew<CHwBitmapBrush>(pDevice);
    if (!m_pBitmapBrush)
    {
        line = 618;
        goto OutOfMemory;
    }
    return S_OK;

OutOfMemory:
    DoStackCapture(E_OUTOFMEMORY, line);
    return E_OUTOFMEMORY;
}

// 0x7FF4E0BF750 CHwBrushPool::GetHwBrush
// The HW brush for a MIL brush: the solid brush recoloured, a pooled gradient brush, or the bitmap brush set to the
// bitmap brush and context.
HRESULT CHwBrushPool::GetHwBrush(CMILBrush *pBrush, const CHwBrushContext &context, CHwBrush **const ppHwBrush)
{
    HRESULT hr = S_OK;
    switch (pBrush->GetType())
    {
    case BrushSolid:
        m_pSolidBrush->SetColor(static_cast<CMILBrushSolid *>(pBrush)->m_color);
        static_cast<CHwBrush *>(m_pSolidBrush)->AddRef();
        *ppHwBrush = m_pSolidBrush;
        return hr;

    case BrushGradientLinear:
        hr = m_pLinearGradientPool->AllocateHwBrush(pBrush, context, ppHwBrush);
        if (FAILED(hr))
            DoStackCapture(hr, 664);
        return hr;

    case BrushBitmap:
        hr = m_pBitmapBrush->SetBrushAndContext(pBrush, context);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 672);
            return hr;
        }
        *ppHwBrush = m_pBitmapBrush;
        return hr;

    default:
        *ppHwBrush = nullptr;
        hr = E_NOTIMPL;
        DoStackCapture(hr, 679);
        return hr;
    }
}
