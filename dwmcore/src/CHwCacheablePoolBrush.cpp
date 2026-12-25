// docs/CHwCacheablePoolBrush.md

#include "CHwCacheablePoolBrush.h"

// (inlined in CHwLinearGradientBrush::CHwLinearGradientBrush, 0x7FF4E15CCD0)
CHwCacheablePoolBrush::CHwCacheablePoolBrush(IMILPoolManager *pManager, CD3DDeviceLevel1 *pDevice)
    : CMILPoolResource(pManager), CHwBrush(pDevice)
{
    m_pNextUnused = nullptr;
    m_link.Blink = &m_link;
    m_link.Flink = &m_link;
    m_fValid = TRUE;
}

// (inlined in CHwLinearGradientBrush::~CHwLinearGradientBrush, 0x7FF4E15CD94)
// Leaves the manager's list of brushes.
CHwCacheablePoolBrush::~CHwCacheablePoolBrush()
{
    LIST_ENTRY *pBlink = m_link.Blink;
    LIST_ENTRY *pFlink = m_link.Flink;
    pBlink->Flink = pFlink;
    pFlink->Blink = pBlink;
}

// 0x7FF4E0DDAF0 CHwCacheablePoolBrush::CacheAddRef
HRESULT CHwCacheablePoolBrush::CacheAddRef()
{
    AddRef();
    return S_OK;
}
