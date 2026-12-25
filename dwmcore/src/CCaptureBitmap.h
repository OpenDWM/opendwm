#pragma once

// docs/CCaptureBitmap.md: the destination of a screen capture: a page-file section the client maps, filled from the back
// buffer. With a rotated monitor the back buffer is rotated too, so the pixels go through a heap copy first.

#include "dwmcore.h"
#include "TMilRect.h"
#include <dxgiformat.h>

class CClientMemoryBitmap;
struct IRenderTargetInternal;

struct MonitorRotationData
{
    UINT rotation;          // +0x00 DISPLAYCONFIG_ROTATION
    UINT uWidth;            // +0x04
    UINT uHeight;           // +0x08
};

class CCaptureBitmap
{
public:
    CCaptureBitmap(const MilPointAndSizeL *pRect, DXGI_FORMAT format, const MonitorRotationData *pRotation);
    ~CCaptureBitmap();

    HRESULT Init();
    HRESULT GetRenderRect(BOOL fInflate, const CMilRectF *prcBounds, CMilRectF *prcRender);
    HRESULT CopyBitsFromBackBuffer(IRenderTargetInternal *pTarget);

    // The reply takes the section.
    HANDLE TakeSection()
    {
        HANDLE h = m_hSection;
        m_hSection = nullptr;
        return h;
    }
    UINT GetSectionSize() const { return m_cbSection; }
    DXGI_FORMAT GetFormat() const { return m_format; }

private:
    MilPointAndSizeL m_rect;            // +0x00
    DXGI_FORMAT m_format;               // +0x10
    UINT m_colorSpace;                  // +0x14 ColorSpace: 2 for the high-precision formats, else 1
    HANDLE m_hSection;                  // +0x18
    UINT m_cbSection;                   // +0x20
    MilPointAndSizeL m_rectBackBuffer;  // +0x24 the rect, rotated
    UINT m_cbStride;                    // +0x34 of the back-buffer copy
    UINT m_cbBuffer;                    // +0x38
    UINT m_rotation;                    // +0x3C
    UINT m_cbSectionStride;             // +0x40
    BYTE *m_pbSection;                  // +0x48 mapped
    BYTE *m_pbBuffer;                   // +0x50 the section, or a heap buffer when rotated
    bool m_fOwnsBuffer;                 // +0x58
    CClientMemoryBitmap *m_pBitmap;     // +0x60 over m_pbBuffer
};
static_assert(sizeof(CCaptureBitmap) == 104, "CCaptureBitmap layout");
