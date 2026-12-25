// docs/CMILMesh3D.md

#include "CMILMesh3D.h"
#include "MilMath.h"
#include "Instrumentation.h"

// The size of an array, or -1 and an overflow error (SizeTMult; it cannot overflow for 32-bit counts).
static HRESULT ArraySize(size_t cbElement, UINT count, size_t *pcb)
{
    if (count != 0 && cbElement > (size_t)-1 / count)
    {
        *pcb = (size_t)-1;
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    *pcb = cbElement * count;
    return S_OK;
}

// 0x7FF4E0ED02C CMILMesh3D::Create
HRESULT CMILMesh3D::Create(CMILFactory *pFactory, UINT cVertices, UINT cIndices, IMILMesh3D **ppMesh)
{
    HRESULT hr = S_OK;
    CMILMesh3D *pMesh = HeapNew<CMILMesh3D>(pFactory, cVertices, cIndices, &hr);
    if (!pMesh)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 144);
        return hr;
    }
    if (FAILED(hr))
    {
        DoStackCapture(hr, 147);
        delete pMesh;
        return hr;
    }
    pMesh->AddRef();
    *ppMesh = pMesh;
    return hr;
}

// 0x7FF4E0ED0E4 CMILMesh3D::CMILMesh3D
// Allocates the positions, texture coordinates and indices (uninitialized); *phr reports a failure.
CMILMesh3D::CMILMesh3D(CMILFactory *pFactory, UINT cVertices, UINT cIndices, HRESULT *phr)
    : CMILObject(pFactory),
      m_pIndices(nullptr),
      m_pPositions(nullptr),
      m_pTextureCoordinates(nullptr),
      m_pDiffuseColors(nullptr),
      m_pBlendColors(nullptr),
      m_cVertices(cVertices),
      m_cIndices(cIndices),
      m_fBoundsValid(FALSE),
      m_cbBlendColors(0),
      m_fReservedA8(false)
{
    HRESULT hr;
    UINT line;
    hr = ArraySize(sizeof(D2DVector3), m_cVertices, &m_cbPositions);
    if (FAILED(hr))
    {
        line = 60;
        goto Error;
    }
    hr = ArraySize(sizeof(D2DVector2), m_cVertices, &m_cbTextureCoordinates);
    if (FAILED(hr))
    {
        line = 61;
        goto Error;
    }
    hr = ArraySize(sizeof(UINT), m_cIndices, &m_cbIndices);
    if (FAILED(hr))
    {
        line = 62;
        goto Error;
    }
    m_cbDiffuseColors = 0;

    if (m_cVertices)
    {
        m_pPositions = (D2DVector3 *)WPF::g_pProcessHeap->Alloc(m_cbPositions);
        if (!m_pPositions)
        {
            line = 77;
            goto OutOfMemory;
        }
        m_pTextureCoordinates = (D2DVector2 *)WPF::g_pProcessHeap->Alloc(m_cbTextureCoordinates);
        if (!m_pTextureCoordinates)
        {
            line = 87;
            goto OutOfMemory;
        }
    }
    if (m_cIndices)
    {
        m_pIndices = (UINT *)WPF::g_pProcessHeap->Alloc(m_cbIndices);
        if (!m_pIndices)
        {
            line = 100;
            goto OutOfMemory;
        }
    }
    *phr = S_OK;
    return;

OutOfMemory:
    hr = E_OUTOFMEMORY;
Error:
    DoStackCapture(hr, line);
    *phr = hr;
}

// 0x7FF4E0E90E0 CMILMesh3D::~CMILMesh3D
// 0x7FF4E0E90A0 CMILMesh3D::`vector deleting destructor'
CMILMesh3D::~CMILMesh3D()
{
    WPF::g_pProcessHeap->Free(m_pIndices);
    WPF::g_pProcessHeap->Free(m_pPositions);
    WPF::g_pProcessHeap->Free(m_pDiffuseColors);
    WPF::g_pProcessHeap->Free(m_pTextureCoordinates);
    WPF::g_pProcessHeap->Free(m_pBlendColors);
}

// 0x7FF4E172474 CMILMesh3D::HrFindInterface
HRESULT CMILMesh3D::HrFindInterface(REFIID riid, void **ppv)
{
    if (riid != IID_IMILMesh3D)
        return E_NOINTERFACE;
    *ppv = static_cast<IMILMesh3D *>(this);
    return S_OK;
}

// 0x7FF4E1724F8 CMILMesh3D::GetDiffuseColors
void CMILMesh3D::GetDiffuseColors(const DWORD *&pColors, size_t &cb) const
{
    pColors = m_pDiffuseColors;
    cb = m_cbDiffuseColors;
}

// 0x7FF4E0EA378 CMILMesh3D::HasBlendColors
bool CMILMesh3D::HasBlendColors() const
{
    return m_cbBlendColors != 0;
}

// 0x7FF4E0ECAB0 CMILMesh3D::CopyTextureCoordinatesFromDoubles
// Converts to float; vertices past the given coordinates get (0, 0). NULL clears them all. The count check against
// cb is on whole 16-byte points.
HRESULT CMILMesh3D::CopyTextureCoordinatesFromDoubles(const MilPoint2D *pCoordinates, size_t cb)
{
    size_t cGiven = cb >> 4;
    if (m_cbTextureCoordinates)
    {
        if (pCoordinates)
        {
            for (UINT i = 0; i < GetNumVertices(); i++, pCoordinates++)
            {
                if (i >= cGiven)
                {
                    m_pTextureCoordinates[i].x = 0.0f;
                    m_pTextureCoordinates[i].y = 0.0f;
                }
                else
                {
                    m_pTextureCoordinates[i].x = (float)pCoordinates->X;
                    m_pTextureCoordinates[i].y = (float)pCoordinates->Y;
                }
            }
        }
        else
        {
            memset(m_pTextureCoordinates, 0, m_cbTextureCoordinates);
        }
    }
    return S_OK;
}

// 0x7FF4E0E7F68 CMILMesh3D::GetBounds
HRESULT CMILMesh3D::GetBounds(CMilPointAndSize3F *pBounds)
{
    HRESULT hr = S_OK;
    if (!m_fBoundsValid)
    {
        hr = CalculateBounds();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 507);
            return hr;
        }
    }
    *pBounds = m_bounds;
    return hr;
}

// 0x7FF4E0ECA6C CMILMesh3D::CopyPositionsFrom
// cb must be the whole array.
HRESULT CMILMesh3D::CopyPositionsFrom(const D2DVector3 *pPositions, size_t cb)
{
    if (m_cbPositions)
    {
        if (cb != m_cbPositions || !pPositions)
        {
            DoStackCapture(E_INVALIDARG, 199);
            return E_INVALIDARG;
        }
        m_fBoundsValid = FALSE;
        memcpy(m_pPositions, pPositions, m_cbPositions);
    }
    return S_OK;
}

// 0x7FF4E172308 CMILMesh3D::CopyTextureCoordinatesFrom
// NULL clears them; the bounds are not invalidated.
HRESULT CMILMesh3D::CopyTextureCoordinatesFrom(const D2DVector2 *pCoordinates, size_t cb)
{
    if (m_cbTextureCoordinates)
    {
        if (!pCoordinates)
        {
            memset(m_pTextureCoordinates, 0, m_cbTextureCoordinates);
        }
        else if (m_cbTextureCoordinates == cb)
        {
            memcpy(m_pTextureCoordinates, pCoordinates, m_cbTextureCoordinates);
        }
        else
        {
            DoStackCapture(E_INVALIDARG, 243);
            return E_INVALIDARG;
        }
    }
    return S_OK;
}

// 0x7FF4E0ECB78 CMILMesh3D::CopyIndicesFrom
HRESULT CMILMesh3D::CopyIndicesFrom(const UINT *pIndices, size_t cb)
{
    if (m_cbIndices)
    {
        if (m_cbIndices != cb || !pIndices)
        {
            DoStackCapture(E_INVALIDARG, 349);
            return E_INVALIDARG;
        }
        memcpy(m_pIndices, pIndices, m_cbIndices);
    }
    return S_OK;
}

// 0x7FF4E0ECBB8 CMILMesh3D::CopyBlendColorsFrom
// One colour per vertex, or none (cb 0 frees them).
HRESULT CMILMesh3D::CopyBlendColorsFrom(const DWORD *pColors, size_t cb)
{
    HRESULT hr = S_OK;
    UINT line;
    if (!cb || m_cbBlendColors != cb)
    {
        WPF::g_pProcessHeap->Free(m_pBlendColors);
        m_pBlendColors = nullptr;
        m_cbBlendColors = 0;
    }
    if (!cb)
        return hr;
    if ((cb >> 2) != m_cVertices || (cb & 3) != 0)
    {
        hr = E_INVALIDARG;
        line = 407;
        goto Error;
    }
    if (m_cbBlendColors != cb)
    {
        m_pBlendColors = (DWORD *)WPF::g_pProcessHeap->Alloc(cb);
        if (!m_pBlendColors)
        {
            hr = E_OUTOFMEMORY;
            line = 392;
            goto Error;
        }
        m_cbBlendColors = cb;
    }
    if (m_cbBlendColors)
        memcpy(m_pBlendColors, pColors, m_cbBlendColors);
    return hr;

Error:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E172360 CMILMesh3D::CloneMesh
HRESULT CMILMesh3D::CloneMesh(IMILMesh3D **ppMesh)
{
    IMILMesh3D *pClone = nullptr;
    UINT line;
    HRESULT hr = Create(m_pFactory, m_cVertices, m_cIndices, &pClone);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 435);
        goto Cleanup;
    }
    hr = pClone->CopyPositionsFrom(m_pPositions, m_cbPositions);
    if (FAILED(hr))
    {
        line = 441;
        goto Error;
    }
    hr = pClone->CopyTextureCoordinatesFrom(m_pTextureCoordinates, m_cbTextureCoordinates);
    if (FAILED(hr))
    {
        line = 442;
        goto Error;
    }
    hr = pClone->CopyIndicesFrom(m_pIndices, m_cbIndices);
    if (FAILED(hr))
    {
        line = 443;
        goto Error;
    }
    hr = pClone->CopyBlendColorsFrom(m_pBlendColors, m_cbBlendColors);
    if (FAILED(hr))
    {
        line = 444;
        goto Error;
    }
    *ppMesh = pClone;
    pClone = nullptr;
    goto Cleanup;

Error:
    DoStackCapture(hr, line);
Cleanup:
    if (pClone)
        pClone->Release();
    return hr;
}

// 0x7FF4E0E905C CMILMesh3D::GetNumVertices
UINT CMILMesh3D::GetNumVertices() const
{
    return m_cVertices;
}

// 0x7FF4E172468 CMILMesh3D::NotifyPositionChange
void CMILMesh3D::NotifyPositionChange()
{
    m_fBoundsValid = FALSE;
}

// 0x7FF4E0EA360 CMILMesh3D::GetPositions
void CMILMesh3D::GetPositions(const D2DVector3 *&pPositions, size_t &cb) const
{
    pPositions = m_pPositions;
    cb = m_cbPositions;
}

// 0x7FF4E0EA348 CMILMesh3D::GetTextureCoordinates
void CMILMesh3D::GetTextureCoordinates(const D2DVector2 *&pCoordinates, size_t &cb) const
{
    pCoordinates = m_pTextureCoordinates;
    cb = m_cbTextureCoordinates;
}

// 0x7FF4E0EA330 CMILMesh3D::GetBlendColors
void CMILMesh3D::GetBlendColors(const DWORD *&pColors, size_t &cb) const
{
    pColors = m_pBlendColors;
    cb = m_cbBlendColors;
}

// 0x7FF4E0EA30C CMILMesh3D::GetIndices
void CMILMesh3D::GetIndices(const UINT *&pIndices, size_t &cb) const
{
    pIndices = m_pIndices;
    cb = m_cbIndices;
}

// 0x7FF4E1724C4 CMILMesh3D::SetPosition
// Does not invalidate the bounds (NotifyPositionChange does).
HRESULT CMILMesh3D::SetPosition(UINT index, const D2DVector3 &position)
{
    if (index >= m_cVertices)
        return E_INVALIDARG;
    m_pPositions[index] = position;
    return S_OK;
}

// 0x7FF4E0EA2C8 CMILMesh3D::GetTextureCoordinateBounds
HRESULT CMILMesh3D::GetTextureCoordinateBounds(CRectF<CoordinateSpace::BaseSampling> *prc)
{
    HRESULT hr = S_OK;
    if (!m_fBoundsValid)
    {
        hr = CalculateBounds();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 533);
            return hr;
        }
    }
    *prc = m_textureCoordinateBounds;
    return hr;
}

// 0x7FF4E0ECD28 CMILMesh3D::CalculateBounds
// The box of the positions (sc_boxEmpty without them) and the rectangle of the texture coordinates (all zero without
// them). Each min/max test is a separate comparison, so NaN coordinates are skipped.
HRESULT CMILMesh3D::CalculateBounds()
{
    HRESULT hr = S_OK;
    m_fBoundsValid = FALSE;
    if (m_pPositions)
    {
        D2DVector3 vMin, vMax;
        hr = D3DXComputeBoundingBox(m_pPositions, m_cVertices, sizeof(D2DVector3), &vMin, &vMax);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 575);
            return hr;
        }
        m_bounds.X = vMin.x;
        m_bounds.LengthX = vMax.x - vMin.x;
        m_bounds.Y = vMin.y;
        m_bounds.Z = vMin.z;
        m_bounds.LengthY = vMax.y - vMin.y;
        m_bounds.LengthZ = vMax.z - vMin.z;
    }
    else
    {
        m_bounds = CMilPointAndSize3F::sc_boxEmpty;
    }

    if (m_pTextureCoordinates)
    {
        float minX = m_pTextureCoordinates[0].x, minY = m_pTextureCoordinates[0].y;
        float maxX = minX, maxY = minY;
        for (UINT i = 1; i < m_cVertices; i++)
        {
            D2DVector2 v = m_pTextureCoordinates[i];
            if (v.x > maxX)
                maxX = v.x;
            if (minX > v.x)
                minX = v.x;
            if (v.y > maxY)
                maxY = v.y;
            if (minY > v.y)
                minY = v.y;
        }
        m_textureCoordinateBounds.left = minX;
        m_textureCoordinateBounds.top = minY;
        m_textureCoordinateBounds.right = maxX;
        m_textureCoordinateBounds.bottom = maxY;
    }
    else
    {
        m_textureCoordinateBounds.bottom = 0.0f;
        m_textureCoordinateBounds.right = 0.0f;
        m_textureCoordinateBounds.top = 0.0f;
        m_textureCoordinateBounds.left = 0.0f;
    }
    m_fBoundsValid = TRUE;
    return hr;
}
