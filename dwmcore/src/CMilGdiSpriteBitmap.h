#pragma once

// docs/CMilGdiSpriteBitmap.md: the bitmap of a redirected window's surface (type 0x38): a section GDI draws in, mapped and
// wrapped in a memory bitmap, or a shared DX surface opened as device textures. It forwards the surface's dirty and visible
// regions to the window nodes that show it, and tracks which part of the surface has content.

#include "CColorKey.h"
#include "CDeviceDependentResource.h"
#include "CFrameInfo.h"
#include "CMilSlaveBitmap.h"
#include "IMilRedirectedGDISurface.h"
#include "Instrumentation.h"

class CBitmapOfDeviceBitmaps;
class CWindowNode;
struct IMILRenderTargetBitmap;
struct IRenderTargetInternal;

class CMilGdiSpriteBitmap : public CMilSlaveBitmap, public CDeviceDependentResource
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    enum Flags : BYTE
    {
        FlagHasToken = 0x01,        // a present history token arrived
        FlagHasDirtyRegion = 0x02,  // a NotifyDirty brought a dirty region
        FlagSuperseded = 0x04,      // a window node moved on to a newer sprite
        FlagDxShared = 0x08,        // in the logical surface map's DX list
        FlagTokenPending = 0x10,    // m_token waits for the next RenderContent
        FlagTexturesLost = 0x20,    // released by the device, not yet ensured again
        FlagNoSection = 0x40,       // created without a section
    };

    explicit CMilGdiSpriteBitmap(CComposition *pComposition);
    ~CMilGdiSpriteBitmap() override;

    // Vtables {for CMilSlaveResource} 0x7FF4E1777F0, {for IDWMPixelFormat} 0x7FF4E17A810, {for
    // CDeviceDependentResource} 0x7FF4E17E858.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30
    HRESULT GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds) override;                // +0x60
    HRESULT GetBitmapSource(IMILBitmapSource **ppSource) override;                              // +0x70
    bool IsDynamic() override { return false; }                                                 // +0x78
    virtual HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_GDISPRITEBITMAP *pCmd);       // +0x88
    virtual HRESULT ProcessUpdateMargins(CMilSlaveHandleTable *pTable,
                                         const MILCMD_GDISPRITEBITMAP_UPDATEMARGINS *pCmd);     // +0x90
    virtual HRESULT ProcessUpdateSurface(CMilSlaveHandleTable *pTable,
                                         const MILCMD_GDISPRITEBITMAP_UPDATESURFACE *pCmd);     // +0x98
    virtual HRESULT ProcessUnmapSection(CMilSlaveHandleTable *pTable,
                                        const MILCMD_GDISPRITEBITMAP_UNMAPSECTION *pCmd);       // +0xA0
    virtual HRESULT ProcessNotifyDirty(CMilSlaveHandleTable *pTable,
                                       const MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY *pCmd);         // +0xA8

    // CDeviceDependentResource
    void ReleaseDeviceResources() override;

    HRESULT NotifyDirty(CMilSlaveHandleTable *pTable, ULONG flags, UINT64 id);
    HRESULT AddDirtyRect(const RECT &rc);
    HRESULT RegisterForSignaling();
    HRESULT AddWindowNode(CWindowNode *pNode);
    void RemoveWindowNode(CWindowNode *pNode) { m_windowNodes.Remove(pNode); }
    HRESULT ClipWithDeviceBitmapAccumRgn(HRGN hrgn);
    HRESULT EnsureTextures(IMilRedirectedGDISurface *pSurface, DXGIFunctionContext::Enum context);
    HRESULT RecreateTextures();
    HRESULT ProcessPresentHistoryToken(const BYTE *pToken);
    HRESULT ForceDirty(DXGIFunctionContext::Enum context);
    bool HasValidDeviceBitmapObject(IMilRedirectedGDISurface **ppSurface);
    bool ExternallyDeviceResourceReleased();

    // The presence of the content a window node may switch to (flags 1 or 2).
    bool HasContent2() const { return (m_spriteFlags & (FlagHasToken | FlagHasDirtyRegion)) != 0; }

protected:
    HRESULT UpdateSurface(DXGI_FORMAT format);
    HRESULT HandleSectionChange(HANDLE hSection, IMilRedirectedGDISurface *pSurface);
    HRESULT RecreateBitmap();
    HRESULT CreateDeviceBitmap(IMilRedirectedGDISurface *pSurface, UINT uWidth, UINT uHeight);
    HRESULT Dirty();
    HRESULT EnsureColorKeyIntermediate();
    HRESULT EnsureFullSurfaceColorKey();
    HRESULT UpdateDirtyAccum(const RECT *prgRects, UINT cRects, bool *pfChanged);

private:
    void DiagnosticsReportSpriteCreation(SIZE_T cbSection);
    void ClearSharedHandles();

public:
    UINT m_surfaceWidth;                        // +0x78
    UINT m_surfaceHeight;                       // +0x7C
    MARGINS m_margins;                          // +0x80
    UINT64 m_hSurface;                          // +0x90 the logical surface's handle
    UINT64 m_updateId;                          // +0x98
    bool m_fReportedSize;                       // +0xA0 counted in the composition's large sprites
    CComposition *m_pCompositionRef;            // +0xA8 a reference
    CBitmapOfDeviceBitmaps *m_pDeviceBitmap;    // +0xB0 m_pBitmap is its IMILBitmap, without a reference
    bool m_fTexturesEnsured;                    // +0xB8
    UINT64 m_rgShared[16];                      // +0xC0
    LUID m_rgLuid[16];                          // +0x140
    UINT m_cShared;                             // +0x1C0
    BYTE m_spriteFlags;                         // +0x1C4 Flags
    ConfirmPresentHistoryToken m_token;         // +0x1C8
    LIST_ENTRY m_dxSharedLink;                  // +0x1F0 CLogicalSurfaceHandleMap's list
    CColorKey m_colorKey;                       // +0x200 the window node's
    UINT m_colorKeyMin;                         // +0x220
    UINT m_colorKeyMax;                         // +0x224
    CColorKey m_colorKeyRange;                  // +0x228 m_colorKey widened by half a step, in sRGB
    IMILRenderTargetBitmap *m_pColorKeyBitmap;  // +0x248
    IRenderTargetInternal *m_pColorKeyTarget;   // +0x250
    DynArray<CWindowNode *, 0> m_windowNodes;   // +0x258 no references
    UINT m_accumMode;                           // +0x278 1: clip with m_rcAccum, 2: no accumulation
    HRGN m_hrgnAccum;                           // +0x280 the area with content when it is not a rectangle
    RECT m_rcAccum;                             // +0x288
    IMilRedirectedGDISurface *m_pSurface;       // +0x298
    UINT m_surfaceType;                         // +0x2A0 REDIRECT_SURFACE_DATA::type
};
static_assert(offsetof(CMilGdiSpriteBitmap, m_surfaceWidth) == 0x78, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_pDeviceBitmap) == 0xB0, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_cShared) == 0x1C0, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_token) == 0x1C8, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_dxSharedLink) == 0x1F0, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_colorKey) == 0x200, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_colorKeyRange) == 0x228, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_windowNodes) == 0x258, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_accumMode) == 0x278, "CMilGdiSpriteBitmap layout");
static_assert(offsetof(CMilGdiSpriteBitmap, m_pSurface) == 0x298, "CMilGdiSpriteBitmap layout");
static_assert(sizeof(CMilGdiSpriteBitmap) == 0x2A8, "CMilGdiSpriteBitmap layout");
