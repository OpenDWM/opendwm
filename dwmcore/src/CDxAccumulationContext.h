#pragma once

// docs/CDxAccumulationContext.md: the DX clip of a window that accumulates DX presents into its surface: the region win32k
// keeps for it (DwmGetDxRgn), as a path.

#include "PathGeometryData.h"

class CMilVisual;
class CWindowNode;

class CDxAccumulationContext
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(CWindowNode *pWindow, CDxAccumulationContext **ppContext);
    static HRESULT ProcessGdiUpdate(CWindowNode *pWindow, bool fSecondary);

    ~CDxAccumulationContext();

    HRESULT UpdateDxClipShape(bool fSecondary);
    void ValidateContent();
    HRESULT CopyDxClipShape(CDxAccumulationContext *pSource);

    explicit CDxAccumulationContext(CWindowNode *pWindow);  // use Create

private:
    UINT GetWindowDirtyIndex();

public:
    CWindowNode *m_pWindow;         // +0x00 no reference
    PathGeometryData m_clipPath;    // +0x08
    BYTE m_reservedF8[8];
    void *m_pPathData;              // +0x100
    UINT m_cbPathData;              // +0x108
    bool m_fContentValid;           // +0x10C the clip shape may be used
    CMilVisual *m_pParent;          // +0x110 what m_dirtyIndex was found under
    UINT m_dirtyIndex;              // +0x118
};
static_assert(offsetof(CDxAccumulationContext, m_clipPath) == 0x08, "CDxAccumulationContext layout");
static_assert(offsetof(CDxAccumulationContext, m_pPathData) == 0x100, "CDxAccumulationContext layout");
static_assert(offsetof(CDxAccumulationContext, m_fContentValid) == 0x10C, "CDxAccumulationContext layout");
static_assert(offsetof(CDxAccumulationContext, m_pParent) == 0x110, "CDxAccumulationContext layout");
static_assert(offsetof(CDxAccumulationContext, m_dirtyIndex) == 0x118, "CDxAccumulationContext layout");
static_assert(sizeof(CDxAccumulationContext) == 288, "CDxAccumulationContext layout");
