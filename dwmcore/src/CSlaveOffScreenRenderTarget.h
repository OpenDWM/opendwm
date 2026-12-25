#pragma once

// docs/CSlaveOffScreenRenderTarget.md: the magnifier's offscreen ("meta bitmap") render target (type 0x23).

#include "CRenderTarget.h"
#include "DynArray.h"
#include <dxgiformat.h>

class CMilVisualGroupDuce;
class CPreComputeContext;
class CSlaveHWndRenderTarget;
class IMilServerChannel;
struct IMILRenderTarget;

// Where the magnified view goes (MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS +0x20).
struct MAGN_UPDATE_TEXTURES_PARAM
{
    int x;                                      // +0x00
    int y;                                      // +0x04
    double rScaleX;                             // +0x08
    double rScaleY;                             // +0x10
    double rDX;                                 // +0x18
    double rDY;                                 // +0x20
};
static_assert(sizeof(MAGN_UPDATE_TEXTURES_PARAM) == 0x28, "MAGN_UPDATE_TEXTURES_PARAM layout");

class CSlaveOffScreenRenderTarget : public CRenderTarget
{
public:
    explicit CSlaveOffScreenRenderTarget(CComposition *pComposition);
    ~CSlaveOffScreenRenderTarget() override;

    // Vtable 0x7FF4E176770.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    HRESULT Render(bool *pfPresentNeeded) override;                                     // +0x48
    HRESULT Present() override;                     // +0x50 PORT10: the slicer's (Windows 7's: CRenderTarget's)
    HRESULT NotifyInvalidDisplaySet() override;     // +0x58 PORT10: the slicer's (Windows 7's: CRenderTarget's)
    HRESULT ProcessInvalidate(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_INVALIDATE *pCmd, const void *pvData,
                              UINT cbData) override;                                    // +0x70
    HRESULT ReleaseTargetForDisplayChange() override { return E_UNEXPECTED; }           // +0x90

    HRESULT ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_METABITMAPRENDERTARGET_CREATE *pCmd);
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_METABITMAPRENDERTARGET *pCmd);
    HRESULT ProcessSetTransform(CMilSlaveHandleTable *pTable, const MILCMD_METABITMAPRENDERTARGET_SETTRANSFORM *pCmd);
    HRESULT ProcessSetColorTransform(CMilSlaveHandleTable *pTable,
                                     const MILCMD_METABITMAPRENDERTARGET_SETCOLORTRANSFORM *pCmd);
    HRESULT ProcessSetFilterList(CMilSlaveHandleTable *pTable, const MILCMD_METABITMAPRENDERTARGET_SETFILTERLIST *pCmd);
    HRESULT ProcessUpdateParams(CMilSlaveHandleTable *pTable, const MAGN_UPDATE_TEXTURES_PARAM *pParams);
    HRESULT AddRndrParam(const MilVisualRenderParameter *pParameter);

    // The capture reply (CaptureMetaRTBitsResponse).
    HRESULT CompleteCaptureResponse(IMilServerChannel *pChannel, UINT64 hSection, HRESULT *phrCapture);
    HRESULT CaptureResponseFailure(IMilServerChannel *pChannel, UINT64 hSection, HRESULT hr);

    // PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8): from the next presented frame on, a rectangle of the screen
    // into the textures, one slice per presented frame (or every n-th), in cells of the rectangle's size, row by row.
    HRESULT ProcessSetSlicer(CMilSlaveHandleTable *pTable, const MILCMD_METABITMAPRENDERTARGET_SETSLICER *pCmd);
    HRESULT StopSlicer(UINT *pcSlices);     // its result; *pcSlices the slices taken
    // The cell of slice iSlice in a texture cxTexture wide; false if not one cell of cx fits in a row.
    static bool GetSliceCell(UINT iSlice, UINT cx, UINT cy, UINT cxTexture, POINT *pptCell);

private:
    HRESULT CreateInternal(CSlaveHWndRenderTarget *pDesktop);
    MilVisualRenderParameter *FindRenderParameter(UINT type) const;
    void ResetSlicer();
    HRESULT Slice(POINT ptCell);

public:
    CPreComputeContext *m_pPreComputeContext;   // +0x38
    CMilSlaveResource *m_pColorTransform;       // +0x40 registered
    CMilSlaveResource *m_pTransform;            // +0x48 registered
    float m_rOffsetX;                           // +0x50
    float m_rOffsetY;                           // +0x54
    DynArray<MilVisualRenderParameter> m_renderParameters;  // +0x58
    IMILRenderTarget *m_pTarget;                // +0x78 the CMetaBitmapRenderTarget
    DWORD m_width;                              // +0x80
    DWORD m_height;                             // +0x84
    bool m_fInvalid;                            // +0x88
    UINT64 m_hwnd;                              // +0x90 from the create command (+0x08)
    DXGI_FORMAT m_format;                       // +0x98
    bool m_fHasAlpha;                           // +0x9C
    DWORD m_colorSpace;                         // +0xA0 1 or 2 by format
    MAGN_UPDATE_TEXTURES_PARAM m_updateParams;  // +0xA8
    BYTE m_params[0xD0];                        // +0xD0 MAGN_ADAPTERTEXTURES
    CMilVisualGroupDuce *m_pFilterList;         // +0x1A0 registered

    // PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8; 10240's CMagnifierRenderTarget +0x258..+0x288).
    struct Slicer
    {
        RECT rcSource;                          // +0x00 in the desktop target's coordinates
        UINT cSlices;                           // +0x10
        UINT cFramesBetween;                    // +0x14
        UINT iSlice;                            // +0x18 the next slice; new textures reset it
        UINT cFramesWaited;                     // +0x1C
        HRESULT hr;                             // +0x20 a failure stops it
        bool fRunning;                          // +0x24
    };
    Slicer m_slicer;                            // +0x1A8
};
static_assert(offsetof(CSlaveOffScreenRenderTarget, m_renderParameters) == 0x58, "CSlaveOffScreenRenderTarget layout");
static_assert(offsetof(CSlaveOffScreenRenderTarget, m_hwnd) == 0x90, "CSlaveOffScreenRenderTarget layout");
static_assert(offsetof(CSlaveOffScreenRenderTarget, m_updateParams) == 0xA8, "CSlaveOffScreenRenderTarget layout");
static_assert(offsetof(CSlaveOffScreenRenderTarget, m_pFilterList) == 0x1A0, "CSlaveOffScreenRenderTarget layout");
static_assert(offsetof(CSlaveOffScreenRenderTarget, m_slicer) == 0x1A8, "CSlaveOffScreenRenderTarget layout");
static_assert(sizeof(CSlaveOffScreenRenderTarget) == 0x1D0, "CSlaveOffScreenRenderTarget layout");
