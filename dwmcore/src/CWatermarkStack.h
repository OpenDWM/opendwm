#pragma once

// docs/CWatermarkStack.md: a growable stack that remembers its high-water mark. Push doubles the capacity (at least
// MinCapacity); every TrimCount-th Optimize call shrinks a buffer more than three times the high-water mark (at least
// MinCapacity) back to it. Elements are copied bytewise and never destroyed. The binary has instances for CBaseMatrix,
// MilRectF, MilBitmapInterpolationMode, CGraphWalker::CFrame, CModelWalker::CFrame, CLayer, CDrawingContext::StackStateType
// and MilVisualRenderParameter *.

#include "WPF.h"
#include "Instrumentation.h"

template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
class CWatermarkStack
{
public:
    CWatermarkStack();
    ~CWatermarkStack();

    void Initialize();
    HRESULT Push(const T &value);
    bool Pop(T *pValue = nullptr);
    HRESULT Top(T *pValue) const;
    const T *GetTopByReference() const;
    BOOL IsEmpty() const;
    void Clear();
    void Optimize();

    UINT GetCount() const { return m_cCount; }
    const T *GetData() const { return m_pData; }

    UINT m_cCount;          // +0x00
    UINT m_cCapacity;       // +0x04
    UINT m_cOptimizeCalls;  // +0x08 Optimize calls since the last trim check
    T *m_pData;             // +0x10
    UINT m_cHighWater;      // +0x18 the largest count since the last trim check
};
typedef CWatermarkStack<__int64, 8, 2, 8> CWatermarkStackLayoutCheck;
static_assert(sizeof(CWatermarkStackLayoutCheck) == 0x20, "CWatermarkStack layout");
static_assert(offsetof(CWatermarkStackLayoutCheck, m_cHighWater) == 0x18, "CWatermarkStack layout");

// 0x7FF4E0E46DC CWatermarkStack<CBaseMatrix,8,2,8>::CWatermarkStack<CBaseMatrix,8,2,8>
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::CWatermarkStack()
{
    Initialize();
}

// 0x7FF4E0E4714 CWatermarkStack<CBaseMatrix,8,2,8>::~CWatermarkStack<CBaseMatrix,8,2,8>
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::~CWatermarkStack()
{
    WPF::g_pProcessHeap->Free(m_pData);
}

// 0x7FF4E0E46FC CWatermarkStack<CGraphWalker::CFrame,64,2,10>::Initialize
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
void CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::Initialize()
{
    m_cCount = 0;
    m_cCapacity = 0;
    m_pData = nullptr;
    m_cOptimizeCalls = 0;
    m_cHighWater = 0;
}

// 0x7FF4E0B7020 CWatermarkStack<CBaseMatrix,8,2,8>::Push
// 0x7FF4E0BE810 CWatermarkStack<TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded>,8,2,8>::Push
// 0x7FF4E0B62D0 CWatermarkStack<MilBitmapInterpolationMode::Enum,64,2,10>::Push
// 0x7FF4E0B750C CWatermarkStack<CGraphWalker::CFrame,64,2,10>::Push
// 0x7FF4E149998 CWatermarkStack<CLayer,64,2,10>::Push
// 0x7FF4E10C140 CWatermarkStack<MilVisualRenderParameter *,8,2,4>::Push
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
HRESULT CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::Push(const T &value)
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    HRESULT hr = S_OK;
    T *pNew = nullptr;
    void *pFree = nullptr;

    if (m_cCount == m_cCapacity)
    {
        UINT64 cGrown = (UINT64)GrowFactor * m_cCapacity;
        if (cGrown > 0xFFFFFFFF)
        {
            hr = hrOverflow;
            DoStackCapture(hr, 76);
            goto Cleanup;
        }

        UINT cNew = (UINT)cGrown > MinCapacity ? (UINT)cGrown : MinCapacity;
        hr = WPF::HrMalloc(0, sizeof(T), cNew, &pNew);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 84);
            pFree = pNew;
            goto Cleanup;
        }

        UINT64 cbCopy = (UINT64)sizeof(T) * m_cCount;
        if (cbCopy > 0xFFFFFFFF)
        {
            hr = hrOverflow;
            DoStackCapture(hr, 86);
            pFree = pNew;
            goto Cleanup;
        }

        memcpy(pNew, m_pData, (UINT)cbCopy);
        WPF::g_pProcessHeap->Free(m_pData);
        m_pData = pNew;
        m_cCapacity = cNew;
    }

    memcpy(&m_pData[m_cCount], &value, sizeof(T));
    ++m_cCount;
    if (m_cCount > m_cHighWater)
        m_cHighWater = m_cCount;

Cleanup:
    WPF::g_pProcessHeap->Free(pFree);
    return hr;
}

// 0x7FF4E0B7AE4 CWatermarkStack<CModelWalker::CFrame,64,2,10>::Pop
// 0x7FF4E0BEC74 CWatermarkStack<CDrawingContext::StackStateType,64,2,10>::Pop
// 0x7FF4E149AE0 CWatermarkStack<CLayer,64,2,10>::Pop
// 0x7FF4E0B6700 CWatermarkStack<TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded>,8,2,8>::Pop (no
// output; popping an empty stack calls an empty assertion stub)
// false when the stack is empty.
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
bool CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::Pop(T *pValue)
{
    if (!m_cCount)
        return false;

    --m_cCount;
    if (pValue)
        memcpy(pValue, &m_pData[m_cCount], sizeof(T));
    return true;
}

// 0x7FF4E0B9370 CWatermarkStack<CBaseMatrix,8,2,8>::Top
// 0x7FF4E0B978C CWatermarkStack<MilBitmapInterpolationMode::Enum,64,2,10>::Top
// 0x7FF4E0BADD0 CWatermarkStack<TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded>,8,2,8>::Top
// 0x7FF4E0BED34 CWatermarkStack<MilVisualRenderParameter *,8,2,4>::Top
// E_FAIL when the stack is empty.
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
HRESULT CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::Top(T *pValue) const
{
    if (IsEmpty())
        return E_FAIL;
    memcpy(pValue, &m_pData[m_cCount - 1], sizeof(T));
    return S_OK;
}

// 0x7FF4E0E88F0 CWatermarkStack<CBaseMatrix,8,2,8>::GetTopByReference
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
const T *CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::GetTopByReference() const
{
    if (IsEmpty())
        return nullptr;
    return &m_pData[m_cCount - 1];
}

// 0x7FF4E0B5A60 CWatermarkStack<CBaseMatrix,8,2,8>::IsEmpty
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
BOOL CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::IsEmpty() const
{
    return m_cCount == 0;
}

// 0x7FF4E0B6740 CWatermarkStack<CGraphWalker::CFrame,64,2,10>::Clear
// The capacity is kept.
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
void CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::Clear()
{
    m_cCount = 0;
}

// 0x7FF4E0B6384 CWatermarkStack<CBaseMatrix,8,2,8>::Optimize
// 0x7FF4E0B6350 CWatermarkStack<TMilRect_<float,MilRectF,MilPointAndSizeF,RectUniqueness::NotNeeded>,8,2,8>::Optimize
// 0x7FF4E0B66C4 CWatermarkStack<CGraphWalker::CFrame,64,2,10>::Optimize
// 0x7FF4E0B6F90 CWatermarkStack<MilBitmapInterpolationMode::Enum,64,2,10>::Optimize
// 0x7FF4E0B72C4 CWatermarkStack<CLayer,64,2,10>::Optimize
// Called between uses: the elements are not kept when the buffer shrinks.
template <typename T, UINT MinCapacity, UINT GrowFactor, UINT TrimCount>
void CWatermarkStack<T, MinCapacity, GrowFactor, TrimCount>::Optimize()
{
    if (m_cOptimizeCalls != TrimCount)
    {
        ++m_cOptimizeCalls;
        return;
    }

    UINT cTarget = m_cHighWater > MinCapacity ? m_cHighWater : MinCapacity;
    UINT64 cLimit = (UINT64)(GrowFactor + 1) * cTarget;
    if (cLimit > 0xFFFFFFFF)
    {
        DoStackCapture(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 225);
    }
    else if ((UINT)cLimit <= m_cCapacity)
    {
        T *pNew = nullptr;
        HRESULT hr = WPF::HrMalloc(0, sizeof(T), cTarget, &pNew);
        if (SUCCEEDED(hr))
        {
            WPF::g_pProcessHeap->Free(m_pData);
            m_cCapacity = cTarget;
            m_pData = pNew;
        }
        else
        {
            DoStackCapture(hr, 242);
        }
    }

    m_cHighWater = 0;
    m_cOptimizeCalls = 0;
}
