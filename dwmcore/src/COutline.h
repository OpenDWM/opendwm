#pragma once

// docs/COutline.md: the scanner subclass that turns the boundary chains into outline figures of a CShape. At each
// junction the left and right boundaries pair up into "pre-figures" (an open run of chains); when a pre-figure's two
// ends meet it becomes a figure of the shape (CPreFigure::AddToShape). CBoolean reuses it with its own classifier.

#include "CScanner.h"
#include "IFigureData.h"

class CShape;
class __single_inheritance COutline;

class COutline : public CScanner
{
public:
    // A run of chains linked through CChain::m_pNextInFigure, from m_pFirst to m_pLast; both ends' m_pOwnerData point
    // here.
    class CPreFigure
    {
    public:
        void Initialize(CChain *pFirst, CChain *pLast);
        HRESULT AddToShape(COutline &outline);
        void Assume(CPreFigure *pOther);

        CChain *m_pFirst;       // +0x00
        CChain *m_pLast;        // +0x08
        BYTE m_rgUnused[0x10];  // +0x10
    };
    static_assert(sizeof(CPreFigure) == 0x20, "CPreFigure layout");

    class CPreFigurePool
    {
    public:
        virtual ~CPreFigurePool() {}

        CPreFigure *AllocatePreFigure(CChain *pFirst, CChain *pLast);
        void Free(CPreFigure *pPreFigure) { m_block.Free(pPreFigure); }

        DECLARE_PROCESS_HEAP_DELETE

        TMemBlockBase<CPreFigure> m_block;      // +0x08
    };

    typedef HRESULT (COutline::*PFNADDVERTEX)(const CVertex *pVertex);
    typedef HRESULT (COutline::*PFNCLOSEFIGURE)();

    COutline(CShape *pShape, double rTolerance);

    HRESULT ProcessTheJunction() override;                      // +0x38
    HRESULT ProcessCurrentVertex(CChain *pChain) override;      // +0x40 (the folded `return S_OK`)

protected:
    HRESULT AddOutlineFigure();
    HRESULT StartFigure(const CChain *pChain);
    HRESULT AddChainToFigure(CChain *pChain);
    HRESULT AddVertexSimple(const CVertex *pVertex);
    HRESULT CloseFigureSimple();
    HRESULT StartPreFigure(CChain *pFirst, CChain *pLast);
    HRESULT AppendPairs(CChain *pHeadFirst, CChain *pHeadLast, CChain *pTailFirst, CChain *pTailLast);
    HRESULT AppendHeadPairs(CChain *pFirst, CChain *pLast, bool &fUnpaired);
    HRESULT AppendTailPairs(CChain *pFirst, CChain *pLast, bool &fUnpaired);
    HRESULT AppendTails(CChain *pLeft, CChain *pRight);
    void Append(CChain *pChain, CChain *pOther, bool fAtTail);
    HRESULT ResetBoth(CChain *&pFirst, CChain *&pLast);
    HRESULT ResetLeft(CChain *&pFirst, CChain *&pLast);

    static bool IsRightBoundary(const CChain *pChain)
    {
        return (((pChain->m_wFlags >> 8) ^ (pChain->m_wFlags >> 12)) & 1) != 0;
    }

public:
    PFNADDVERTEX m_pfnAddVertex;            // +0x200 AddVertexSimple
    PFNCLOSEFIGURE m_pfnCloseFigure;        // +0x208 CloseFigureSimple
    CPreFigurePool m_preFigures;            // +0x210
    CShape *m_pShape;                       // +0x230
    IFigureBuilder *m_pFigure;              // +0x238 the figure being written
    bool m_fChainGoesUp;                    // +0x240 (set per chain, not read: for other AddVertex hooks)
    bool m_fForward;                        // +0x241 the chain is walked from its first vertex
};
static_assert(sizeof(COutline::PFNADDVERTEX) == 8, "COutline member pointers");
static_assert(offsetof(COutline, m_preFigures) == 0x210, "COutline layout");
static_assert(offsetof(COutline, m_pShape) == 0x230, "COutline layout");
static_assert(sizeof(COutline) == 0x248, "COutline layout");
