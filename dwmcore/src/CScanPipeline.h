#pragma once

// docs/CScanPipeline.md: a list of scan-line operators that converts a row between two pixel formats through
// intermediate buffers; ScanPipelineBuilder assembles it. The operands are stored relative to the item array and
// materialized by Run (the item array may move while it grows).

#include "PixelConvert.h"
#include "DynArrayImpl.h"

class CHalftone;

// One operator of the pipeline (48 bytes).
struct PipelineItem
{
    ScanOpFunc pfnOp;           // +0x00
    ScanOpParams params;        // +0x08 dest, src, reserved, data
    UINT opId;                  // +0x28 the builder's operation number whose destination this item writes
};
static_assert(sizeof(PipelineItem) == 0x30, "PipelineItem layout");

class CScanPipeline
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CScanPipeline();
    virtual ~CScanPipeline();                           // +0x00 (vtable 0x7FF4E179C58)
    virtual void ReleaseExpensiveResources();           // +0x08
    virtual void OnReleaseExpensiveResources() {}       // +0x10 (a folded `ret`; name (guess))
    virtual void ResetPipeline();                       // +0x18

    // dst is the first format, src the second (both overloads). The DXGI form ignores its last argument.
    HRESULT InitializeForFormatConversion(DXGI_FORMAT dstFormat, DXGI_FORMAT srcFormat, UINT width, BYTE unused = 0);
    HRESULT InitializeForFormatConversion(MilPixelFormat::Enum dstFormat, MilPixelFormat::Enum srcFormat,
                                          const ColorPalette *pSrcPalette, MilBitmapPaletteType::Enum paletteType,
                                          MilBitmapDitherType::Enum ditherType, ColorPalette *pDstPalette, UINT width,
                                          BYTE alphaThreshold);
    void Run(void *pvDst, const void *pvSrc, UINT width, int x, int y);

    INT64 ConvertPipelinePointerToOffset(const void **ppv);

protected:
    void UpdatePipelinePointers(void *pvDst, const void *pvSrc);
    void **ConvertOffsetToPipelinePointer(INT64 offset);

public:
    DynArrayImpl<0> m_items;                // +0x008 PipelineItem
    PipelineItem m_rgInlineItems[10];       // +0x028
    PipelineParams m_params;                // +0x208
    DynArrayImpl<0> m_destRefs;             // +0x218 offsets of the operands that receive the destination row
    INT64 m_rgInlineDestRefs[3];            // +0x238
    DynArrayImpl<0> m_srcRefs;              // +0x250 offsets of the operands that receive the source row
    INT64 m_rgInlineSrcRefs[2];             // +0x270
    void *m_rgpBuffers[3];                  // +0x280 three intermediate rows of 16 * width bytes (one block)
    const ColorPalette *m_pSrcPalette;      // +0x298 the operator data of Convert_1/2/4/8_32bppARGB
    ColorPalette *m_pClonedPalette;         // +0x2A0 the source palette grown to the format's size (owned)
    CHalftone *m_pHalftone;                 // +0x2A8 (owned)
};
static_assert(offsetof(CScanPipeline, m_params) == 0x208, "CScanPipeline layout");
static_assert(offsetof(CScanPipeline, m_destRefs) == 0x218, "CScanPipeline layout");
static_assert(offsetof(CScanPipeline, m_srcRefs) == 0x250, "CScanPipeline layout");
static_assert(offsetof(CScanPipeline, m_rgpBuffers) == 0x280, "CScanPipeline layout");
static_assert(sizeof(CScanPipeline) == 0x2B0, "CScanPipeline layout");

// docs/ScanPipelineBuilder.md: appends operators to a CScanPipeline, passing each one's output to the next through the
// intermediate buffers. The first operator reads the source row; End points the last one at the destination row.
class ScanPipelineBuilder
{
public:
    // Where an operand points: the pipeline's destination or source row, or intermediate buffer 0..2.
    enum BufferLocation
    {
        BufferLocation_Destination = 1,
        BufferLocation_Source = 2,
        BufferLocation_Intermediate0 = 3,
    };
    enum BuilderMode {};
    enum Subpipe {};

    ScanPipelineBuilder(CScanPipeline *pPipeline, void **rgpBuffers, BuilderMode mode);

    HRESULT AddOp_Binary(ScanOpFunc pfnOp, OpSpecificData *pData, Subpipe subpipe);
    HRESULT Append_Convert_Interchange(DXGI_FORMAT dstFormat, DXGI_FORMAT srcFormat, Subpipe subpipe);
    HRESULT Append_Convert_Interchange(MilPixelFormat::Enum dstFormat, MilPixelFormat::Enum srcFormat,
                                       Subpipe subpipe);
    HRESULT Append_Convert_NonHalftoned(DXGI_FORMAT dstFormat, DXGI_FORMAT srcFormat, int fSkipAlphaOps,
                                        Subpipe subpipe);
    HRESULT Append_Convert_NonHalftoned(MilPixelFormat::Enum dstFormat, MilPixelFormat::Enum srcFormat,
                                        int fSkipAlphaOps, Subpipe subpipe);
    HRESULT Append_Convert_BGRA32bpp_Grayscale(Subpipe subpipe);
    HRESULT End();

protected:
    HRESULT AddOperation(ScanOpFunc pfnOp, OpSpecificData *pData, UINT opId, PipelineItem **ppItem);
    HRESULT AddBufferReference(void **ppv, BufferLocation location);
    HRESULT AddBufferReference(const void **ppv, BufferLocation location);
    BufferLocation GetFreeIntermediateBuffer();
    void ReleaseBuffer(BufferLocation location);
    void PingPongBuffer(Subpipe subpipe);
    HRESULT ConvertDestBufferReferences();

public:
    CScanPipeline *m_pPipeline;     // +0x00
    void **m_rgpBuffers;            // +0x08 CScanPipeline::m_rgpBuffers
    BYTE m_rgfFree[4];              // +0x10 intermediate buffers 0..2 free (the 4th absorbs the overflow write)
    UINT m_cOps;                    // +0x14 operations added
    BufferLocation m_current;       // +0x18 where the last operation wrote
    UINT m_reserved1C;              // +0x1C
    UINT m_opId;                    // +0x20 the current operation number
    UINT m_reserved24;              // +0x24
};
static_assert(sizeof(ScanPipelineBuilder) == 0x28, "ScanPipelineBuilder layout");
