#pragma once

// docs/CMilSlaveRenderData.md: the content of a visual, a stream of render instructions (opcode 25). The handles in the
// instructions are replaced by indices into the resource list (+0x60) when the stream arrives; Draw replays it into an
// IDrawingContext (layer 9).

#include "CMilSlaveResource.h"
#include "CMilDataStreamWriter.h"
#include "TMilRect.h"

struct IDrawingContext;
class CDrawingContext;
class CRenderDataDrawFrame;
class CSwRenderTargetGetBounds;
class CMilVisual;
struct CMilScheduleRecord;

// docs/CRenderDataDrawFrame.md: a dry run nested in a render data stream.
class CRenderDataDrawFrame
{
public:
    ULONG Release();

    CSwRenderTargetGetBounds *m_pTarget;    // +0x00
    CDrawingContext *m_pContext;            // +0x08
    int m_depth;                            // +0x10
    CMilRectF *m_prcBounds;                 // +0x18
    CRenderDataDrawFrame *m_pParent;        // +0x20 a reference
    volatile LONG m_cRef;                   // +0x28
};
static_assert(sizeof(CRenderDataDrawFrame) == 0x30, "CRenderDataDrawFrame layout");

// The render instructions (the op DWORD of each record, after its size DWORD).
namespace MilRenderDataOp
{
    enum Enum
    {
        DrawBitmap = 104,           // 'h' p0 bitmap
        DrawGlass = 105,            // 'i' p0-p3 geometries, p4-p5 colours, p6-p8 doubles
        DrawMesh2D = 106,           // 'j' p0 mesh 2D, p1 image source
        DrawOcclusionRect = 107,    // 'k' 32 bytes (a no-op in SP1)
        DrawVisual = 108,           // 'l' p0 visual
        DrawRectangle = 109,        // 'm' MilPointAndSizeD, p8 brush
        DrawRectangleAnimate = 110, // 'n' MilPointAndSizeD, p8 brush, p9 rect value
        DrawGeometry = 111,         // 'o' p0 brush, p1 geometry
        DrawImage = 112,            // 'p' MilPointAndSizeD, p8 image source
        DrawImageAnimate = 113,     // 'q' MilPointAndSizeD, p8 image source, p9 rect value
        DrawGlyphRun = 114,         // 'r' p0 brush, p1 glyph run
        DrawScene3D = 115,          // 's' p0 scene 3D
        PushClip = 116,             // 't' p0 geometry
        PushOpacity = 117,          // 'u' double
        PushOpacityAnimate = 118,   // 'v' double, p2 double value
        PushTransform = 119,        // 'w' p0 transform
        Pop = 120,                  // 'x'
    };
}

class CMilSlaveRenderData : public CMilSlaveResource
{
public:
    explicit CMilSlaveRenderData(CComposition *pComposition);
    ~CMilSlaveRenderData() override;

    // Vtable 0x7FF4E177AA0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_RENDERDATA *pCmd, const void *pvData, UINT cbData);
    HRESULT Draw(IDrawingContext *pContext);
    // PORT10: not in the original (docs/dcomp-plan.md D2h). One DrawVisual of pVisual.
    HRESULT SetDrawVisual(CMilVisual *pVisual);

private:
    void DestroyRenderData();
    HRESULT GetHandles(CMilSlaveHandleTable *pTable);
    HRESULT DrawGlass(IDrawingContext *pContext, CMilSlaveResource **ppResources, UINT cResources,
                      const void *pRecord);
    HRESULT EndBoundingFrame(int *pDepth, CRenderDataDrawFrame **ppFrame, IDrawingContext **ppContext,
                             IDrawingContext *pBaseContext);

public:
    CComposition *m_pComposition;                       // +0x20
    CMilScheduleRecord *m_pScheduleRecord;              // +0x28
    CMilDataStreamWriter m_stream;                      // +0x30 the instructions
    DynArray<CMilSlaveResource *, 1> m_resources;       // +0x60 index 0 is NULL
};
static_assert(offsetof(CMilSlaveRenderData, m_stream) == 0x30, "CMilSlaveRenderData layout");
static_assert(offsetof(CMilSlaveRenderData, m_resources) == 0x60, "CMilSlaveRenderData layout");
static_assert(sizeof(CMilSlaveRenderData) == 0x80, "CMilSlaveRenderData layout");
