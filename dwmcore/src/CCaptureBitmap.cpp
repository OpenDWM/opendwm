// docs/CCaptureBitmap.md

#include "CCaptureBitmap.h"
#include "CSystemMemoryBitmap.h"
#include "IMILRenderTarget.h"
#include "Instrumentation.h"
#include "PixelFormat.h"
#include <math.h>

static bool IsCaptureFormat(DXGI_FORMAT format)
{
    return format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT ||
           format == DXGI_FORMAT_R16G16B16A16_UNORM || format == DXGI_FORMAT_R10G10B10A2_UNORM ||
           format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_R8_UNORM ||
           format == DXGI_FORMAT_B8G8R8A8_UNORM || format == DXGI_FORMAT_B8G8R8X8_UNORM;
}

// 0x7FF4E10E6B8 CCaptureBitmap::CCaptureBitmap
CCaptureBitmap::CCaptureBitmap(const MilPointAndSizeL *pRect, DXGI_FORMAT format, const MonitorRotationData *pRotation)
{
    m_format = format;
    m_colorSpace = 1;
    m_hSection = nullptr;
    m_rect = *pRect;
    m_cbSection = 0;
    m_cbStride = 0;
    m_cbBuffer = 0;
    m_cbSectionStride = 0;
    m_pbSection = nullptr;
    m_pbBuffer = nullptr;
    m_fOwnsBuffer = false;
    m_pBitmap = nullptr;
    m_rotation = pRotation->rotation;
    if (format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT)
        m_colorSpace = 2;

    switch (m_rotation)
    {
    case 2:
        m_rectBackBuffer.X = pRect->Y;
        m_rectBackBuffer.Y = pRotation->uWidth - pRect->X - pRect->Width;
        m_rectBackBuffer.Width = pRect->Height;
        m_rectBackBuffer.Height = pRect->Width;
        break;
    case 3:
        m_rectBackBuffer.X = pRotation->uWidth - pRect->X - pRect->Width;
        m_rectBackBuffer.Y = pRotation->uHeight - pRect->Y - pRect->Height;
        m_rectBackBuffer.Width = pRect->Width;
        m_rectBackBuffer.Height = pRect->Height;
        break;
    case 4:
        m_rectBackBuffer.X = pRotation->uHeight - pRect->Y - pRect->Height;
        m_rectBackBuffer.Y = pRect->X;
        m_rectBackBuffer.Width = pRect->Height;
        m_rectBackBuffer.Height = pRect->Width;
        break;
    default:
        m_rectBackBuffer = *pRect;
        break;
    }
}

// 0x7FF4E10D3EC CCaptureBitmap::~CCaptureBitmap
CCaptureBitmap::~CCaptureBitmap()
{
    if (m_pBitmap)
        m_pBitmap->Release();
    if (m_fOwnsBuffer)
        GpFree(m_pbBuffer);
    if (m_pbSection)
        UnmapViewOfFile(m_pbSection);
    if (m_hSection)
    {
        CloseHandle(m_hSection);
        m_hSection = nullptr;
    }
}

// 0x7FF4E10E770 CCaptureBitmap::Init
HRESULT CCaptureBitmap::Init()
{
    HRESULT hr;
    UINT line;
    UINT64 cb;

    if (!IsCaptureFormat(m_format))
    {
        hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
        line = 99;
        goto Failed;
    }

    hr = HrCalcDWordAlignedScanlineStride(m_rectBackBuffer.Width, m_format, &m_cbStride);
    if (FAILED(hr))
    {
        line = 107;
        goto Failed;
    }
    cb = static_cast<UINT64>(m_rectBackBuffer.Height) * m_cbStride;
    if (cb > 0xFFFFFFFF)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        line = 111;
        goto Failed;
    }
    m_cbBuffer = static_cast<UINT>(cb);

    if (m_rotation != 1)
    {
        hr = HrCalcDWordAlignedScanlineStride(m_rect.Width, m_format, &m_cbSectionStride);
        if (FAILED(hr))
        {
            line = 129;
            goto Failed;
        }
        cb = static_cast<UINT64>(m_cbSectionStride) * m_rect.Height;
        if (cb > 0xFFFFFFFF)
        {
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            line = 133;
            goto Failed;
        }
    }

    m_cbSection = static_cast<UINT>(cb);
    m_hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, m_cbSection, nullptr);
    // (The original clears the last error before reading it, so these failures are MILERR_WIN32ERROR.)
    SetLastError(0);
    if (!m_hSection)
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        if (hr >= 0)
            hr = MILERR_WIN32ERROR;
        line = 145;
        goto Failed;
    }
    m_pbSection = static_cast<BYTE *>(MapViewOfFile(m_hSection, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, m_cbSection));
    SetLastError(0);
    if (!m_pbSection)
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        if (hr >= 0)
            hr = MILERR_WIN32ERROR;
        line = 152;
        goto Failed;
    }

    if (m_rotation == 1)
    {
        m_pbBuffer = m_pbSection;
    }
    else
    {
        hr = WPF::HrAlloc(0, m_cbBuffer, &m_pbBuffer);
        if (FAILED(hr))
        {
            line = 170;
            goto Failed;
        }
        m_fOwnsBuffer = true;
    }

    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CClientMemoryBitmap));
        m_pBitmap = pv ? new (pv) CClientMemoryBitmap() : nullptr;
    }
    if (!m_pBitmap)
    {
        hr = E_OUTOFMEMORY;
        line = 179;
        goto Failed;
    }
    m_pBitmap->AddRef();
    hr = m_pBitmap->HrInit(m_rectBackBuffer.Width, m_rectBackBuffer.Height, m_format, false,
                           static_cast<ColorSpace>(m_colorSpace), m_cbBuffer, m_pbBuffer, m_cbStride);
    if (FAILED(hr))
    {
        line = 190;
        goto Failed;
    }
    return hr;

Failed:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E10E970 CCaptureBitmap::GetRenderRect
// A capture of content with blur renders a margin of twice the blur's reach, inside the target.
HRESULT CCaptureBitmap::GetRenderRect(BOOL fInflate, const CMilRectF *prcBounds, CMilRectF *prcRender)
{
    float left = static_cast<float>(m_rectBackBuffer.X);
    float top = static_cast<float>(m_rectBackBuffer.Y);
    float right = static_cast<float>(m_rectBackBuffer.X + m_rectBackBuffer.Width);
    float bottom = static_cast<float>(m_rectBackBuffer.Y + m_rectBackBuffer.Height);
    prcRender->left = left;
    prcRender->top = top;
    prcRender->right = right;
    prcRender->bottom = bottom;
    if (fInflate)
    {
        float rMargin = static_cast<float>(static_cast<int>(ceilf(6.8999996f))) * 2.0f;
        prcRender->left = left - rMargin;
        prcRender->right = rMargin + right;
        prcRender->top = top - rMargin;
        prcRender->bottom = rMargin + bottom;
        prcRender->Intersect(*prcBounds);
    }
    return S_OK;
}

// 0x7FF4E10C934 CCaptureBitmap::CopyBitsFromBackBuffer
// Rotated pixels (32 bits each) are turned back into the section.
HRESULT CCaptureBitmap::CopyBitsFromBackBuffer(IRenderTargetInternal *pTarget)
{
    RECT rc;
    rc.left = m_rectBackBuffer.X;
    rc.top = m_rectBackBuffer.Y;
    rc.right = m_rectBackBuffer.Width + m_rectBackBuffer.X;
    rc.bottom = m_rectBackBuffer.Y + m_rectBackBuffer.Height;
    HRESULT hr = pTarget->GetBits(&rc, static_cast<IMILBitmap *>(m_pBitmap), 0, 0);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 297);
        return hr;
    }
    if (m_rotation == 1)
        return hr;

    const BYTE *pbSource = m_pbBuffer;
    BYTE *pbLine = m_pbSection;
    UINT uCol = 0;
    UINT uRow = 0;
    for (int y = 0; y < m_rect.Height; y++)
    {
        DWORD *pdwDest = reinterpret_cast<DWORD *>(pbLine);
        for (int x = 0; x < m_rect.Width; x++)
        {
            switch (m_rotation)
            {
            case 2:
                uCol = y;
                uRow = m_rect.Width - x - 1;
                break;
            case 3:
                uCol = m_rect.Width - x - 1;
                uRow = m_rect.Height - y - 1;
                break;
            case 4:
                uRow = x;
                uCol = m_rect.Height - y - 1;
                break;
            }
            *pdwDest++ = *reinterpret_cast<const DWORD *>(pbSource + uRow * m_cbStride + 4 * uCol);
        }
        pbLine += m_cbSectionStride;
    }
    return hr;
}
