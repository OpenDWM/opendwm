#pragma once

// docs/CMILMesh3D.md: a triangle mesh of fixed vertex and index counts: positions, texture coordinates, indices and
// optional blend colours, with cached position and texture-coordinate bounds.

#include "CMILObject.h"
#include "CMilPointAndSize3F.h"
#include "CBaseMatrix.h"

// {3DA1B28D-4B61-40B9-A0C1-1FA2E230437E} (0x7FF4E183AC8)
extern const IID IID_IMILMesh3D;

class IMILMesh3D : public IUnknown
{
public:
    virtual HRESULT GetBounds(CMilPointAndSize3F *pBounds) = 0;                             // +0x18
    virtual HRESULT CopyPositionsFrom(const D2DVector3 *pPositions, size_t cb) = 0;         // +0x20
    virtual HRESULT CopyTextureCoordinatesFrom(const D2DVector2 *pCoordinates, size_t cb) = 0; // +0x28
    virtual HRESULT CopyIndicesFrom(const UINT *pIndices, size_t cb) = 0;                   // +0x30
    virtual HRESULT CopyBlendColorsFrom(const DWORD *pColors, size_t cb) = 0;               // +0x38
    virtual HRESULT CloneMesh(IMILMesh3D **ppMesh) = 0;                                     // +0x40
    virtual UINT GetNumVertices() const = 0;                                                // +0x48
    virtual void NotifyPositionChange() = 0;                                                // +0x50
    virtual void Reserved58() = 0;                                                          // +0x58 (empty; name unknown)
    virtual void GetPositions(const D2DVector3 *&pPositions, size_t &cb) const = 0;         // +0x60
    virtual void GetTextureCoordinates(const D2DVector2 *&pCoordinates, size_t &cb) const = 0; // +0x68
    virtual void GetBlendColors(const DWORD *&pColors, size_t &cb) const = 0;               // +0x70
    virtual void GetIndices(const UINT *&pIndices, size_t &cb) const = 0;                   // +0x78
    virtual HRESULT SetPosition(UINT index, const D2DVector3 &position) = 0;                // +0x80
};

class CMILMesh3D : public CMILObject, public IMILMesh3D
{
public:
    static HRESULT Create(CMILFactory *pFactory, UINT cVertices, UINT cIndices, IMILMesh3D **ppMesh);

    CMILMesh3D(CMILFactory *pFactory, UINT cVertices, UINT cIndices, HRESULT *phr);    // (private in the original)
    ~CMILMesh3D() override;

    // Vtables 0x7FF4E178150 (CMILObject), 0x7FF4E179D20 (IMILMesh3D).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;
    virtual void GetDiffuseColors(const DWORD *&pColors, size_t &cb) const;                     // +0x28
    virtual bool HasBlendColors() const;                                                        // +0x30
    virtual HRESULT CopyTextureCoordinatesFromDoubles(const MilPoint2D *pCoordinates, size_t cb);  // +0x38

    // IMILMesh3D
    HRESULT GetBounds(CMilPointAndSize3F *pBounds) override;
    HRESULT CopyPositionsFrom(const D2DVector3 *pPositions, size_t cb) override;
    HRESULT CopyTextureCoordinatesFrom(const D2DVector2 *pCoordinates, size_t cb) override;
    HRESULT CopyIndicesFrom(const UINT *pIndices, size_t cb) override;
    HRESULT CopyBlendColorsFrom(const DWORD *pColors, size_t cb) override;
    HRESULT CloneMesh(IMILMesh3D **ppMesh) override;
    UINT GetNumVertices() const override;
    void NotifyPositionChange() override;
    void Reserved58() override {}       // (folded: 0x7FF4E0B44CC)
    void GetPositions(const D2DVector3 *&pPositions, size_t &cb) const override;
    void GetTextureCoordinates(const D2DVector2 *&pCoordinates, size_t &cb) const override;
    void GetBlendColors(const DWORD *&pColors, size_t &cb) const override;
    void GetIndices(const UINT *&pIndices, size_t &cb) const override;
    HRESULT SetPosition(UINT index, const D2DVector3 &position) override;

    HRESULT GetTextureCoordinateBounds(CRectF<CoordinateSpace::BaseSampling> *prc);

private:
    HRESULT CalculateBounds();

public:
    UINT *m_pIndices;                       // +0x20
    D2DVector3 *m_pPositions;               // +0x28
    D2DVector2 *m_pTextureCoordinates;      // +0x30
    DWORD *m_pDiffuseColors;                // +0x38 (not set in dwmcore)
    DWORD *m_pBlendColors;                  // +0x40
    UINT m_cVertices;                       // +0x48
    UINT m_cIndices;                        // +0x4C
    CMilPointAndSize3F m_bounds;            // +0x50
    CRectF<CoordinateSpace::BaseSampling> m_textureCoordinateBounds;    // +0x68
    BOOL m_fBoundsValid;                    // +0x78 both bounds
    size_t m_cbPositions;                   // +0x80
    size_t m_cbTextureCoordinates;          // +0x88
    size_t m_cbIndices;                     // +0x90
    size_t m_cbDiffuseColors;               // +0x98
    size_t m_cbBlendColors;                 // +0xA0
    bool m_fReservedA8;                     // +0xA8 false (not read in dwmcore)
};
static_assert(offsetof(CMILMesh3D, m_pIndices) == 0x20, "CMILMesh3D layout");
static_assert(offsetof(CMILMesh3D, m_bounds) == 0x50, "CMILMesh3D layout");
static_assert(offsetof(CMILMesh3D, m_fBoundsValid) == 0x78, "CMILMesh3D layout");
static_assert(offsetof(CMILMesh3D, m_cbBlendColors) == 0xA0, "CMILMesh3D layout");
static_assert(sizeof(CMILMesh3D) == 0xB0, "CMILMesh3D layout");
