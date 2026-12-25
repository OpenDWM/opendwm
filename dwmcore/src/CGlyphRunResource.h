#pragma once

// docs/CGlyphRunResource.md: a run of glyphs of a glyph cache (opcode 84) and its realizations, one per scale and face
// (opcodes 85 and 86). The drawing code picks the realization closest to the scale it draws at.

#include "CMilSlaveResource.h"
#include "CGlyphRunStorage.h"
#include "CBaseMatrix.h"

class CGlyphRunRealization;
class CMilSlaveGlyphCache;

class CGlyphRunResource : public CMilSlaveResource
{
public:
    explicit CGlyphRunResource(CComposition *pComposition);
    ~CGlyphRunResource() override;

    // Vtable 0x7FF4E177AF0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30

    HRESULT ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_GLYPHRUN_CREATE *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT ProcessAddRealization(CMilSlaveHandleTable *pTable, const MILCMD_GLYPHRUN_ADDREALIZATION *pCmd);
    HRESULT ProcessRemoveRealization(CMilSlaveHandleTable *pTable, const MILCMD_GLYPHRUN_REMOVEREALIZATION *pCmd);
    void Disable();
    void GetBounds(CRectF<CoordinateSpace::LocalRenderingHPC> *prcBounds, const CBaseMatrix *pMatrix);
    bool GetAvailableScale(float *pScaleX, float *pScaleY, UINT *pFaceIndex, UINT *pFaceFlags, UINT64 *pSignature,
                           CGlyphRunRealization **ppRealization);

private:
    HRESULT AddRealization(UINT index, UINT faceIndex);
    HRESULT RemoveRealization(UINT index);
    void FreeRealizations();
    static double InspectScaleQuality(double scaleX, double desiredX, double scaleY, double desiredY);

public:
    CGlyphRunStorage m_storage;                             // +0x20
    CMilSlaveGlyphCache *m_pGlyphCache;                     // +0x38 a reference
    DynArray<CGlyphRunRealization *, 0> m_realizations;     // +0x40 by realization index; inline storage for 2
    CGlyphRunRealization *m_rgpInlineRealizations[2];       // +0x60
    UINT m_cRealizations;                                   // +0x70 the non-NULL ones
};
static_assert(offsetof(CGlyphRunResource, m_storage) == 0x20, "CGlyphRunResource layout");
static_assert(offsetof(CGlyphRunResource, m_pGlyphCache) == 0x38, "CGlyphRunResource layout");
static_assert(offsetof(CGlyphRunResource, m_realizations) == 0x40, "CGlyphRunResource layout");
static_assert(offsetof(CGlyphRunResource, m_cRealizations) == 0x70, "CGlyphRunResource layout");
static_assert(sizeof(CGlyphRunResource) == 0x78, "CGlyphRunResource layout");
