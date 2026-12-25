#pragma once

// docs/CTessellator.md: the scanner subclass that triangulates the filled region. Every pair of boundary chains
// (left, right) bounds a band; each band keeps a chain of vertex references (its "reflex chain"), and triangles are
// cut off while the new vertex sees a convex corner (the monotone-polygon algorithm).

#include "CScanner.h"
#include "IGeometrySink.h"

class CTessellator : public CScanner
{
public:
    class CVertexRefPool;

    // A vertex of a band's reflex chain.
    class CVertexRef
    {
    public:
        void Initialize(const CVertex *pVertex);
        void LinkTo(CVertexRef *pNext);
        CVertexRef *Split(CVertexRefPool &pool);

        const CVertex *m_pVertex;   // +0x00
        CVertexRef *m_pPrev;        // +0x08
        CVertexRef *m_pNext;        // +0x10
    };
    static_assert(sizeof(CVertexRef) == 0x18, "CVertexRef layout");

    class CVertexRefPool
    {
    public:
        virtual ~CVertexRefPool() {}

        CVertexRef *AllocateVertexRef(const CVertex *pVertex);
        void Free(CVertexRef *pRef) { m_block.Free(pRef); }

        DECLARE_PROCESS_HEAP_DELETE

        TMemBlockBase<CVertexRef> m_block;      // +0x08
    };

    // The original builds it inline in CGeneralFillTessellator::SendGeometry (the scanner's tolerance is 0.25 there).
    CTessellator(IGeometrySink *pSink, double rTolerance) : CScanner(rTolerance), m_pSink(pSink) {}

    HRESULT ProcessTheJunction() override;                  // +0x38
    HRESULT ProcessCurrentVertex(CChain *pChain) override;  // +0x40

private:
    HRESULT ProcessAsRight(CChain *pChain, CVertexRef *pRef);
    HRESULT ProcessAsLeft(CChain *pChain, CVertexRef *pRef);
    HRESULT ProcessAllTails(CChain *pFirst, CChain *pLast);
    HRESULT CreateBands(CChain *pFirst, CChain *pLast);
    HRESULT MergeTheBands(CChain *pLeft, CChain *pRight);
    HRESULT SplitTheBand(CChain *pLeft, CChain *pRight);
    HRESULT Connect(CChain *pChain, CVertexRef *pRef);
    HRESULT SendTriangle(const CVertex *pA, const CVertex *pB, const CVertex *pC, UINT line);

    // The chain bounds a band on its right: the inside bit, inverted by CBoolean's flip flag.
    static bool IsRightBoundary(const CChain *pChain)
    {
        return (((pChain->m_wFlags >> 8) ^ (pChain->m_wFlags >> 12)) & 1) != 0;
    }

public:
    IGeometrySink *m_pSink;         // +0x200
    CVertexRefPool m_refs;          // +0x208
};
static_assert(offsetof(CTessellator, m_pSink) == 0x200, "CTessellator layout");
static_assert(sizeof(CTessellator) == 0x228, "CTessellator layout");
