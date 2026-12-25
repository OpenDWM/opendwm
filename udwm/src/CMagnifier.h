#pragma once

#include "CBaseObject.h"
#include "CVisual.h"

#include <dxgiformat.h>

class CResource;

#pragma pack(push, 4)

// One render-target texture of a magnifier (24 bytes; not interpreted by udwm). dwmcore matches data[1] and data[2]
// against identifiers of each display and passes data[0] to the device's render-target creation.
struct MAGN_TEXTURE
{
    ULONGLONG data[3];
};

// The window filter list of DWMCMD 0x4000004A: n1 windows whose top-level visual is filtered, then n2 windows
// whose content visual is (at most 26 in total).
struct MAGN_FILTERLIST
{
    UINT cTopLevel;                 // +0x00
    UINT cContent;                  // +0x04
    HWND rghwnd[26];                // +0x08
};
static_assert(sizeof(MAGN_FILTERLIST) == 216, "MAGN_FILTERLIST");

// The render-target textures of DWMCMD 0x4000004B.
struct MAGN_ADAPTERTEXTURES
{
    UINT cTextures;                 // +0x00
    DXGI_FORMAT format;             // +0x04 returned in the capture reply
    UINT width;                     // +0x08 sent with every capture
    UINT height;                    // +0x0C
    MAGN_TEXTURE textures[8];       // +0x10
};
static_assert(sizeof(MAGN_ADAPTERTEXTURES) == 208, "MAGN_ADAPTERTEXTURES");

// The capture request's parameters (40 bytes, passed through to dwmcore): the source offset and a 2x2 scale matrix.
struct MAGN_UPDATE_TEXTURES_PARAM
{
    int x;                          // +0x00
    int y;                          // +0x04
    double m11, m12, m21, m22;      // +0x08
};
static_assert(sizeof(MAGN_UPDATE_TEXTURES_PARAM) == 40, "MAGN_UPDATE_TEXTURES_PARAM");

// The reply written over the DWMCMD 0x4000004C request (40 bytes).
struct MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY
{
    UINT Type;                      // +0x00 DWMCMD 0x4000004D
    HRESULT hr;                     // +0x04
    UINT fHasSharedHandle;          // +0x08 marshal type 4 only
    ULONGLONG hShared;              // +0x0C
    DWORD dwReply;                  // +0x14 from dwmcore's reply
    UINT cTextures;                 // +0x18
    DXGI_FORMAT format;             // +0x1C
    UINT width;                     // +0x20
    UINT height;                    // +0x24
};
static_assert(sizeof(MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY) == 40, "BITSREPLY");

// PORT10: OpenDWM's reply to DWMCMD 0x4F000018 (docs/magnifier-plan.md §8.3), 10240's 44 bytes: Windows 7's reply and
// the slices a slicer took.
struct MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITSREPLY
{
    MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY reply;    // +0x00
    UINT cSlices;                   // +0x28
};
static_assert(sizeof(MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITSREPLY) == 44, "OPENDWM CAPTURERTBITSREPLY");

// PORT10: a slicer's parameters (docs/magnifier-plan.md §8; 10240's MAGN_SLICER_PARAM, 24 bytes): the rectangle of the
// screen it copies, how many copies, and how many presented frames it lets pass between two.
struct MAGN_SLICER_PARAM
{
    RECT rcSource;                  // +0x00
    UINT cSlices;                   // +0x10
    UINT cFramesBetween;            // +0x14
};
static_assert(sizeof(MAGN_SLICER_PARAM) == 24, "MAGN_SLICER_PARAM");

#pragma pack(pop)

// docs/CMagnifier.md: the composition side of one magnifier window: an off-screen (meta-bitmap) render target
// of the scene, with a source transform, colour effect and window filter list.
class CMagnifier : public CBaseObject
{
public:
    static HRESULT Create(HWND hwnd, int flags, MIL_CHANNEL__ *pChannel, CVisual *pVisual, CMagnifier **ppMagnifier);

    HRESULT OnSetColorEffect(const MilColorTransform &transform);
    HRESULT OnModifyWindowFilterList(const MAGN_FILTERLIST *pList);
    HRESULT OnSetRenderTargetTextures(const MAGN_ADAPTERTEXTURES *pTextures);
    // PORT10: fSlicer and *pcSlices are OpenDWM's slicer (docs/magnifier-plan.md §8): fSlicer asks for the slicer's
    // result instead of a capture, and *pcSlices gets the slices taken (0 unless a slicer answered).
    void OnCaptureRTBits(ULONGLONG qwParam, DWORD dwFlags, bool fSlicer, const MAGN_UPDATE_TEXTURES_PARAM *pParam,
                         MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY *pReply, UINT *pcSlices, HRESULT *phr);
    HRESULT OnSetSlicer(const MAGN_SLICER_PARAM *pParam);

protected:
    CMagnifier(HWND hwnd, int flags, MIL_CHANNEL__ *pChannel, CVisual *pVisual);
    ~CMagnifier() override;
    HRESULT Initialize();
    HRESULT OnCaptureRTBitsWorker(ULONGLONG qwParam, DWORD dwFlags, bool fSlicer, const MAGN_UPDATE_TEXTURES_PARAM *pParam,
                                  MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY *pReply, UINT *pcSlices);
    void CopyTextures(const MAGN_ADAPTERTEXTURES *pTextures, UINT cTextures);

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    MIL_CHANNEL__ *m_pChannel;      // +0x10
    CVisual *m_pVisual;             // +0x18 the scene the magnifier renders (CDesktopManager's scene root)
    CResource *m_pMagResource;      // +0x20 TYPE_OFFSCREENRENDERTARGET
    CResource *m_pMatrixResource;   // +0x28 TYPE_MATRIXTRANSFORM
    CResource *m_pColorResource;    // +0x30 TYPE_COLORTRANSFORMRESOURCE, on the first non-identity effect
    CResource *m_pFilterResource;   // +0x38 TYPE_VISUALGROUP, on the first filter list
    HWND m_hwnd;                    // +0x40
    BYTE m_fFlags;                  // +0x48 the create message's flags != 0 (not used)
    MilColorTransform m_colorTransform;     // +0x4C last colour effect sent
    UINT m_cTextures;               // +0xB0
    UINT m_width;                   // +0xB4
    UINT m_height;                  // +0xB8
    DXGI_FORMAT m_format;           // +0xBC
    MAGN_TEXTURE m_textures[8];     // +0xC0
};
static_assert(offsetof(CMagnifier, m_colorTransform) == 0x4C, "CMagnifier layout");
static_assert(offsetof(CMagnifier, m_cTextures) == 0xB0, "CMagnifier layout");
static_assert(offsetof(CMagnifier, m_textures) == 0xC0, "CMagnifier layout");
static_assert(sizeof(CMagnifier) == 0x180, "CMagnifier layout");
