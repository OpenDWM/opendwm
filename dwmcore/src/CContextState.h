#pragma once

// docs/CContextState.md: the state of a drawing call: the transforms, clip, render options, lights and display settings.
// Pulled forward from layer 9 (CHwSurfaceRenderTarget's draw paths read it, EndLayerInternal makes one).

#include "CBaseMatrix.h"
#include "CBaseRenderTarget.h"
#include "CMILLight.h"
#include "CMILMatrix.h"
#include "D2DMatrix.h"
#include "DisplaySettings.h"
#include "DynArray.h"
#include "milcore.h"

struct D2DVector2;

// CContextState +0x160: what a brush or bitmap draw takes from the render data (names from the offsets' readers).
struct BitmapRenderOptions
{
    DWORD fFlags;               // +0x00 bit 0: rcSource holds a source rectangle
    CBaseMatrix matSource;      // +0x04
    MilPointAndSizeL rcSource;  // +0x44
    MilBitmapInterpolationMode::Enum interpolationMode;     // +0x54
    bool fPrefilterEnable;      // +0x58
    float rPrefilterThreshold;  // +0x5C
    MilCompositingMode::Enum compositingMode;               // +0x60
};
static_assert(offsetof(BitmapRenderOptions, rcSource) == 0x44, "BitmapRenderOptions layout");
static_assert(offsetof(BitmapRenderOptions, interpolationMode) == 0x54, "BitmapRenderOptions layout");
static_assert(offsetof(BitmapRenderOptions, compositingMode) == 0x60, "BitmapRenderOptions layout");
static_assert(sizeof(BitmapRenderOptions) == 0x64, "BitmapRenderOptions layout");

struct CContextState
{
    explicit CContextState(int fSkipMatrices);
    ~CContextState();

    CBaseMatrix m_worldMatrix;              // +0x000 (fields of the 3-D pass after it)
    D2DMatrix m_mat3DWorld;                 // +0x040
    D2DMatrix m_mat3DView;                  // +0x080
    D2DMatrix m_mat3DProjection;            // +0x0C0
    CBaseMatrix m_mat3DHomogeneousToDevice; // +0x100
    bool m_fUsesWorldSpace;                 // +0x140
    bool m_f3D;                             // +0x141
    // OpenDWM (docs/accent-plan.md §10): BlurShapes blurs the backdrop of the window the walk is in, as a capture layer
    // keeps it (c_uWindowBackdropLayer), instead of the target. Set around one call (CDrawingContext::DrawBackdropBlur).
    bool m_fWindowBackdrop;                 // +0x142 (padding in the original)
    UINT m_u144;                            // +0x144 4
    UINT m_cullMode;                        // +0x148 1; 2 selects the other 3-D rasterizer state
    CAliasedClip m_aliasedClip;             // +0x14C
    BitmapRenderOptions *m_pRenderOptions;  // +0x160
    CBaseMatrix m_worldToDevice;            // +0x168
    UINT m_u1A8;                            // +0x1A8
    const DisplaySettings *m_pDisplaySettings;  // +0x1B0
    CMILLightData m_lightData;              // +0x1B8 (its +0x58 is an ambient light, +0x70 and +0x90 are arrays)
    void *m_p278;                           // +0x278
};
static_assert(offsetof(CContextState, m_f3D) == 0x141, "CContextState layout");
static_assert(offsetof(CContextState, m_aliasedClip) == 0x14C, "CContextState layout");
static_assert(offsetof(CContextState, m_pRenderOptions) == 0x160, "CContextState layout");
static_assert(offsetof(CContextState, m_worldToDevice) == 0x168, "CContextState layout");
static_assert(offsetof(CContextState, m_pDisplaySettings) == 0x1B0, "CContextState layout");
static_assert(offsetof(CContextState, m_lightData) == 0x1B8, "CContextState layout");
static_assert(offsetof(CContextState, m_p278) == 0x278, "CContextState layout");
static_assert(sizeof(CContextState) == 0x280, "CContextState layout");

class CMILMesh3D;

void CombineContextState3DTransforms(const CContextState *pContextState,
                                     CMultiOutSpaceMatrix<CoordinateSpace::Local3D> *pMatrix);
HRESULT ApplyProjectedMeshTo2DState(const CContextState *pContextState, CMILMesh3D *pMesh,
                                    const CMILSurfaceRect &rcClip,
                                    CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> *pmatTextureToIdeal,
                                    CMILSurfaceRect *prcBounds, bool *pfVisible,
                                    CRectF<CoordinateSpace::BaseSampling> *prcTexture, D2DVector2 *pvecDDXY);
