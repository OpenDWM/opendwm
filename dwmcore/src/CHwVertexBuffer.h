#pragma once

// docs/CHwVertexBuffer.md: the base of the device's two CPU-side vertex accumulators (CHwTVertexBuffer<T>), and the
// base of their builders, which turn the tessellators' geometry into expanded vertices.

#include "DynArray.h"
#include "IGeometrySink.h"
#include "TMilRect.h"

class CD3DDeviceLevel1;
class CHwPipeline;
class CHwConstantColorSource;
class CBufferDispenser;

// The vertex attributes (WPF's MilVertexFormatAttribute; a MilVertexFormat is a set of them). The UVn values are
// cumulative masks; one texture stage is 0x100 << stage.
enum MilVertexFormatAttribute
{
    MILVFAttrNone = 0x0,
    MILVFAttrXY = 0x1,
    MILVFAttrZ = 0x2,
    MILVFAttrXYZ = 0x3,
    MILVFAttrNormal = 0x4,
    MILVFAttrDiffuse = 0x8,
    MILVFAttrSpecular = 0x10,
    MILVFAttrUV1 = 0x100,
    MILVFAttrUV2 = 0x300,
    MILVFAttrUV3 = 0x700,
    MILVFAttrUV4 = 0xF00,
    MILVFAttrUV5 = 0x1F00,
    MILVFAttrUV6 = 0x3F00,
    MILVFAttrUV7 = 0x7F00,
    MILVFAttrUV8 = 0xFF00,
};
typedef DWORD MilVertexFormat;

// The waffling of one texture stage (CHwTVertexMappings::SetWaffling).
enum WaffleModeFlags
{
    WaffleModeNone = 0x0,
    WaffleModeEnabled = 0x1,
    WaffleModeFlipXOnOdd = 0x2,     // mirror U in odd tiles
    WaffleModeFlipYOnOdd = 0x4,     // mirror V in odd tiles
};

class CHwVertexBuffer
{
public:
    class Builder;

    // The vtables of the two instances: V2 0x7FF4E17B120, V8 0x7FF4E17E238.
    virtual void SendVertexFormat(CD3DDeviceLevel1 *pDevice) const = 0;    // +0x00
    virtual HRESULT DrawPrimitive(CD3DDeviceLevel1 *pDevice) const = 0;    // +0x08
    virtual BOOL IsEmpty() const = 0;                                      // +0x10

protected:
    CHwVertexBuffer() : m_pBuilder(nullptr) {}

public:
    DynArray<WORD> m_rgIndices;     // +0x08 (only its count is read: IsEmpty)
    Builder *m_pBuilder;            // +0x28 the builder filling it (BeginBuilding)
};
static_assert(offsetof(CHwVertexBuffer, m_rgIndices) == 0x08, "CHwVertexBuffer layout");
static_assert(sizeof(CHwVertexBuffer) == 0x30, "CHwVertexBuffer layout");

// The builder interface (vtable 0x7FF4E17DAE0). Allocated from a CBufferDispenser.
class CHwVertexBuffer::Builder : public IGeometrySink
{
public:
    static HRESULT Create(MilVertexFormat mvfIn, MilVertexFormat mvfOut, MilVertexFormatAttribute mvfaAntiAliasScaleLocation,
                          CHwPipeline *pPipeline, CD3DDeviceLevel1 *pDevice, CBufferDispenser *pBufferDispenser,
                          Builder **ppBuilder);

    // IGeometrySink: +0x00 AddIndexedVertices, +0x08 SetTransformMapping, +0x10 AddTriangle, +0x18 AddParallelogram.
    virtual BOOL IsEmpty() = 0;                                                                         // +0x20
    virtual ~Builder() {}                                                                               // +0x28
    virtual HRESULT DrawPrimitive(CD3DDeviceLevel1 *pDevice) = 0;                                       // +0x30
    virtual HRESULT SetConstantMapping(MilVertexFormatAttribute mvfaDestination,
                                       const CHwConstantColorSource *pSource) = 0;                      // +0x38
    virtual HRESULT SetTextureMapping(DWORD dwStage, DWORD dwSourceCoordIndex,
                                      const MILMatrix3x2 *pmatDevicePointToTextureUV) = 0;              // +0x40
    virtual HRESULT SetWaffling(DWORD dwStage, const CMilPointAndSizeF *pSubrect, WaffleModeFlags mode) = 0;    // +0x48
    virtual HRESULT FinalizeMappings() = 0;                                                             // +0x50
    virtual void SetOutsideBounds(const CMILSurfaceRect *prcBounds, bool fNeedInside) = 0;              // +0x58
    virtual bool HasOutsideBounds() const = 0;                                                          // +0x60
    virtual HRESULT BeginBuilding() = 0;                                                                // +0x68
    virtual HRESULT EndBuilding(CHwVertexBuffer **ppVertexBuffer) = 0;                                  // +0x70
    virtual int GetVertexType() const = 0;                                                              // +0x78 VertexType::Enum
    virtual HRESULT FlushInternal(CHwVertexBuffer **ppVertexBuffer) = 0;                                // +0x80

    // The deleting destructor gives the memory back to the dispenser (0x7FF4E0C0460).
    static void __cdecl operator delete(void *pv);

    int GetViewportTop() const { return m_iViewportTop; }

    friend struct DeviceTestAccess;     // tests/DeviceDiffTests.cpp

protected:
    Builder() : m_pPipelineNoRef(nullptr), m_pDeviceNoRef(nullptr), m_mvfIn(0), m_mvfaAntiAliasScaleLocation(0) {}

    static void TransferUIntIndicesAsWords(const UINT *rguInputIndices, WORD *rgwOutputIndices, UINT cIndices);

public:
    CHwPipeline *m_pPipelineNoRef;                  // +0x08 told of the vertex buffer before it is drawn
    CD3DDeviceLevel1 *m_pDeviceNoRef;               // +0x10
    int m_iViewportTop;                             // +0x18 the device viewport's top, at BeginBuilding
    MilVertexFormat m_mvfIn;                        // +0x1C what the geometry supplies
    MilVertexFormat m_mvfGenerated;                 // +0x20 what expansion generates (wanted & ~supplied)
    DWORD m_mvfaAntiAliasScaleLocation;             // +0x24 MILVFAttrDiffuse: the supplied +0x0C is a coverage to scale by
};
static_assert(offsetof(CHwVertexBuffer::Builder, m_mvfaAntiAliasScaleLocation) == 0x24, "CHwVertexBuffer::Builder layout");
static_assert(sizeof(CHwVertexBuffer::Builder) == 0x28, "CHwVertexBuffer::Builder layout");
