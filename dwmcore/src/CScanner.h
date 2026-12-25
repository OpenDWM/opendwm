#pragma once

// docs/CScanner.md: the sweep-line core of the fill tessellator and the outline/boolean builder. Figures arrive through
// IPopulationSink, are snapped to an integer grid and split into y-monotone chains; the sweep then visits every vertex
// and junction in decreasing (y, x) order, splits chains at their exact intersections (RobustIntersections) and
// classifies them with the fill rule. Subclasses produce the output from the two hooks ProcessTheJunction and
// ProcessCurrentVertex (CTessellator: triangles; COutline / CBoolean: outline figures).

#include "IPopulationSink.h"
#include "RobustIntersections.h"
#include "TMemBlockBase.h"
#include "CHeap.h"
#include "TMilRect.h"

class CScanner : public IPopulationSink
{
public:
    class CVertex;
    class __single_inheritance CChain;
    class CVertexPool;
    class CChainPool;
    class CIntersectionPool;

    typedef RobustIntersections::CLineSegmentIntersection CLineSegmentIntersection;
    typedef RobustIntersections::COMPARISON COMPARISON;

    // Chain flags (CChain::m_wFlags).
    enum : WORD
    {
        CHAIN_DIRECTION_UP = 0x0010,    // the chain was built from a figure going up (vertices inserted at the head)
        CHAIN_COINCIDENT_RIGHT = 0x0020,    // its current edge coincides with the right neighbour's
        CHAIN_INSIDE_LEFT = 0x0100,     // classification bits (winding: the region left of it is inside, ...)
        CHAIN_REDUNDANT = 0x0200,       // inside on both sides: not part of the output
        CHAIN_COINCIDENT_PAIR = 0x0400, // one of two coincident chains (CJunction::Classify)
        CHAIN_FLIPPED = 0x1000,         // CBoolean: the inside bit is inverted
        CHAIN_DISCARDED = 0x2000,       // CBoolean: dropped by the combine mode
    };

    // ---- Edge intersections ------------------------------------------------------------------------------------

    // Where a crossing lies on one edge (embedded in CVertex at +0x38, and the head of CIntersectionResult).
    class CEdgeIntersection
    {
    public:
        void Copy(const CEdgeIntersection &other);
        double GetParameterAlongSegment() const;
        COMPARISON CompareWithSameSegmentIntersection(const CEdgeIntersection &other) const;

        int m_fOnCD;                                    // +0x00 the record's CD parameter applies (else AB)
        CLineSegmentIntersection::LOCATION m_location;  // +0x04
        const CVertex *m_pOtherEdge;                    // +0x08 the start vertex of the crossing edge
        CLineSegmentIntersection *m_pRecord;            // +0x10
    };
    static_assert(sizeof(CEdgeIntersection) == 0x18, "CEdgeIntersection layout");

    // The result of crossing two edges, for one of them.
    class CIntersectionResult : public CEdgeIntersection
    {
    public:
        bool IntersectSegments(const CVertex *pEdgeA, const CVertex *pEdgeB, CLineSegmentIntersection::LOCATION &locA,
                               CLineSegmentIntersection::LOCATION &locB);
        void FormDualIntersectionOnCD(const CIntersectionResult &other, const CVertex *pEdge);

        bool m_fExact;      // +0x18 the crossing is an end point: m_pt holds it
        GpPointR m_pt;      // +0x20
    };
    static_assert(sizeof(CIntersectionResult) == 0x30, "CIntersectionResult layout");

    // ---- Vertices ----------------------------------------------------------------------------------------------

    // A vertex of a chain. Kind 0 is a grid point that starts an edge (m_pPartner = the edge's end); kinds 1 (a
    // crossing, exact location in m_edge) and 2 (a split point) lie on an edge (m_pPartner = the edge's start).
    class CVertex
    {
    public:
        enum : int
        {
            KIND_POINT = 0,
            KIND_INTERSECTION = 1,
            KIND_SPLIT_POINT = 2,
        };

        void InitializeAtPoint(const GpPointR &pt, bool fGridPoint);
        void InitializeAtIntersection(const CEdgeIntersection &edge, const GpPointR &ptApprox);
        void InitializeAsCopy(const CVertex &other);
        void InsertAsTail(CVertex *&pTail);
        void InsertAsHead(CVertex *&pHead);
        void LinkEdgeTo(CVertex *pNext);
        void Attach(CVertex *pOther);

        COMPARISON CompareWith(const CVertex *pOther) const;
        CLineSegmentIntersection::SIDEINDICATOR LocateVertex(const CVertex *pOther) const;
        HRESULT Intersect(const CVertex *pOther, bool &fIntersect, CIntersectionResult &resultThis,
                          CIntersectionResult &resultOther) const;
        HRESULT IntersectWithSegment(const CVertex *pEdge, bool &fIntersect, CIntersectionResult &result) const;
        bool QueryAndSetEdgeIntersection(CLineSegmentIntersection::LOCATION location, CIntersectionResult &result) const;
        GpPointR EvalIntersectApproxCoordinates(const CEdgeIntersection &edge) const;

        bool IsPoint() const { return m_kind == KIND_POINT || m_kind == KIND_SPLIT_POINT; }
        // The edge this vertex lies on: from its start (a kind 0 vertex) to the start's partner.
        const CVertex *GetEdgeStart() const { return m_kind ? m_pPartner : this; }
        const CVertex *GetEdgeEnd() const { return m_kind ? m_pPartner->m_pPartner : m_pPartner; }

        int m_kind;                     // +0x00
        GpPointR m_pt;                  // +0x08 grid coordinates (approximate for kind 1)
        bool m_fSmooth;                 // +0x18
        CVertex *m_pNext;               // +0x20
        CVertex *m_pPrev;               // +0x28
        CVertex *m_pPartner;            // +0x30
        CEdgeIntersection m_edge;       // +0x38 kind 1: the crossing (kind 2: m_location = 3)
    };
    static_assert(sizeof(CVertex) == 0x50, "CVertex layout");
    static_assert(offsetof(CVertex, m_edge) == 0x38, "CVertex layout");

    // ---- Chains ------------------------------------------------------------------------------------------------

    class CChain
    {
    public:
        typedef void (CChain::*PFNCLASSIFY)(const CChain *pLeft);

        void Initialize(CVertexPool *pVertexPool, CChainPool *pChainPool, MilFillMode::Enum fillMode, WORD wFlags);
        void Reset();
        HRESULT StartWith(const GpPointR &pt);
        HRESULT StartWithCopyOf(const CVertex *pVertex);
        HRESULT TryAdd(const GpPointR &pt, bool &fUp, bool &fAccepted);
        HRESULT InsertVertexAt(const GpPointR &pt);
        void Append(CChain *pOther);
        void MoveOn();

        void InsertBetween(CChain *pLeft, CChain *pRight);
        static void LinkLeftRight(CChain *pLeft, CChain *pRight);
        // Members in the binary, which calls them on a NULL chain too (the walk then returns NULL).
        static CChain *GoLeftWhileRedundant(CChain *pChain, WORD wMask);
        static CChain *GoRightWhileRedundant(CChain *pChain, WORD wMask);
        bool CoincidesWith(const CChain *pOther) const;

        HRESULT SplitAtVertex(CVertex *pVertex, CChain *&pNewChain);
        HRESULT SplitAtExactPoint(const GpPointR &pt, CChain *&pNewChain);
        HRESULT SplitAtIntersection(const CIntersectionResult &result, CChain *&pNewChain);
        HRESULT SplitAtIncidentVertex(const CVertex *pVertex, CIntersectionPool &pool, CChain *&pNewChain);

        void ClassifyWinding(const CChain *pLeft);
        void ContinueWinding(const CChain *pLeft);
        void ClassifyAlternate(const CChain *pLeft);
        void ContinueAlternate(const CChain *pLeft);

        bool IsAtLastEdge() const { return m_pCursor->m_pNext == m_pLast; }

        CVertex *m_pFirst;              // +0x00
        CVertex *m_pCursor;             // +0x08 the start of the current edge
        CVertex *m_pLast;               // +0x10
        CChain *m_pRight;               // +0x18 the active list (and junction sequences)
        CChain *m_pLeft;                // +0x20
        CVertexPool *m_pVertexPool;     // +0x28
        CChainPool *m_pChainPool;       // +0x30
        void *m_pOwnerData;             // +0x38 the subclass's data (CTessellator::CVertexRef, COutline::CPreFigure)
        CChain *m_pNextInFigure;        // +0x40 COutline: the next chain of a pre-figure
        WORD m_wFlags;                  // +0x48
        short m_nWinding;               // +0x4A
        UINT m_uHeapIndex;              // +0x4C the slot in the candidate heap
        PFNCLASSIFY m_pfnClassify;      // +0x50 ClassifyWinding / ClassifyAlternate
        PFNCLASSIFY m_pfnContinue;      // +0x58 ContinueWinding / ContinueAlternate
    };
    static_assert(sizeof(CChain::PFNCLASSIFY) == 8, "CChain member pointers");
    static_assert(sizeof(CChain) == 0x60, "CChain layout");

    // ---- Pools: each has a vtable with only its destructor (all folded to 0x7FF4E17E300) -----------------------

    class CVertexPool
    {
    public:
        CVertexPool() : m_cVertices(0) {}
        virtual ~CVertexPool() {}

        HRESULT AllocateVertex(CVertex *&pVertex);
        HRESULT AllocateVertexAtPoint(const GpPointR &pt, bool fGridPoint, CVertex *&pVertex);
        HRESULT AllocateVertexAtIntersection(const CEdgeIntersection &edge, const GpPointR &ptApprox,
                                             CVertex *&pVertex);
        HRESULT CopyVertex(const CVertex *pSource, CVertex *&pVertex);
        void Free(CVertex *pVertex) { m_block.Free(pVertex); }

        DECLARE_PROCESS_HEAP_DELETE

        TMemBlockBase<CVertex> m_block;     // +0x08
        UINT m_cVertices;                   // +0x20 compared with 65534; nothing increments it in the binary
    };
    static_assert(sizeof(CVertexPool) == 0x28, "CVertexPool layout");

    class CChainPool
    {
    public:
        CChainPool() : m_fillMode(MilFillMode::Winding), m_wFlags(0) {}
        virtual ~CChainPool() {}

        CChain *AllocateChain(CVertexPool &vertexPool);
        HRESULT SetNext();
        void Free(CChain *pChain) { m_block.Free(pChain); }

        DECLARE_PROCESS_HEAP_DELETE

        TMemBlockBase<CChain> m_block;      // +0x08
        MilFillMode::Enum m_fillMode;       // +0x20 CScanner::SetFillMode writes it
        WORD m_wFlags;                      // +0x24 the initial flags of new chains (CBoolean: the operand bit)
    };
    static_assert(sizeof(CChainPool) == 0x28, "CChainPool layout");

    class CIntersectionPool
    {
    public:
        virtual ~CIntersectionPool() {}

        HRESULT AllocateIntersection(CLineSegmentIntersection *&pIntersection);
        void Free(CLineSegmentIntersection *pIntersection) { m_block.Free(pIntersection); }

        DECLARE_PROCESS_HEAP_DELETE

        TMemBlockBase<CLineSegmentIntersection> m_block;   // +0x08
    };
    static_assert(sizeof(CIntersectionPool) == 0x20, "CIntersectionPool layout");

    // Vtable 0x7FF4E17E308: the destructor (folded), Classify.
    class CClassifier
    {
    public:
        virtual ~CClassifier() {}
        virtual void Classify(CChain *pLeftNeighbour, CChain *pFirst, CChain *pLeft);

        DECLARE_PROCESS_HEAP_DELETE
    };

    // ---- Heap elements -----------------------------------------------------------------------------------------

    // Chains waiting to start, ordered by their first vertex (top = the greatest).
    struct CMasterChain
    {
        static const bool c_fTracksHeapIndex = false;
        CMasterChain(CChain *p = nullptr) : pChain(p) {}
        int HeapCompare(const CMasterChain &other) const { return pChain->m_pFirst->CompareWith(other.pChain->m_pFirst); }
        CChain *pChain;
    };

    // Active chains, ordered by the end of their current edge; each chain records its slot.
    struct CCandidateChain
    {
        static const bool c_fTracksHeapIndex = true;
        CCandidateChain(CChain *p = nullptr) : pChain(p) {}
        int HeapCompare(const CCandidateChain &other) const
        {
            return pChain->m_pCursor->m_pNext->CompareWith(other.pChain->m_pCursor->m_pNext);
        }
        void SetHeapIndex(UINT index) const { pChain->m_uHeapIndex = index; }
        UINT GetHeapIndex() const { return pChain->m_uHeapIndex; }
        CChain *pChain;
    };

    // ---- Chain building ----------------------------------------------------------------------------------------

    // Turns figures into y-monotone chains: a new chain starts at every turning point; the master heap collects the
    // finished chains. Vtable 0x7FF4E17E318 (CFlatteningSink, with AcceptPoint).
    class CChainList : public CFlatteningSink
    {
    public:
        CChainList();

        HRESULT StartFigure(const GpPointR &pt);
        HRESULT AddVertex(const GpPointR &pt);
        HRESULT EndFigure(const GpPointR &pt, bool fClosed);
        HRESULT Insert(CChain *pChain);
        HRESULT AcceptPoint(const GpPointR &pt, double t, bool &fAborted) override;

        CChain *m_pCurrent;                     // +0x08 the chain being built
        CChain *m_pFirst;                       // +0x10 the figure's first chain (joined with the last at the end)
        CVertexPool m_vertexPool;               // +0x18
        CChainPool m_chainPool;                 // +0x40
        GpPointR m_ptStart;                     // +0x68
        GpPointR m_ptLast;                      // +0x78
        CHeap<CMasterChain, 6> m_masterHeap;    // +0x88
    };
    static_assert(offsetof(CChainList, m_vertexPool) == 0x18, "CChainList layout");
    static_assert(offsetof(CChainList, m_masterHeap) == 0x88, "CChainList layout");
    static_assert(sizeof(CChainList) == 0xE0, "CChainList layout");

    // The chains currently crossing the sweep line, left to right.
    class CActiveList
    {
    public:
        CActiveList() : m_pHead(nullptr) {}

        bool Locate(CChain *pChain, CChain *&pLeft, CChain *&pRight);
        void Insert(CChain *pFirst, CChain *pLast, CChain *pLeft, CChain *pRight);
        void Remove(CChain *pFirst, CChain *pLast);

        CChain *m_pHead;
    };

    // Everything that meets at the current vertex: the chains ending there ([m_pEndFirst, m_pEndLast] in the active
    // list) and the chains starting there (the sequence [m_pSeqFirst, m_pSeqLast], sorted left to right).
    class CJunction
    {
    public:
        void Initialize();
        HRESULT ProcessAtHead(CChain *pChain, CChain *pLeft, CChain *pRight, bool fOnEdge);
        HRESULT ProcessAtTail(CChain *pChain, CChain *pLeft, CChain *pRight);
        HRESULT Flush();
        void Classify();
        void InsertHead(CChain *pChain);

        const CVertex *m_pVertex;               // +0x00
        CChain *m_pEndFirst;                    // +0x08
        CChain *m_pEndLast;                     // +0x10
        CChain *m_pSeqFirst;                    // +0x18
        CChain *m_pSeqLast;                     // +0x20
        CChain *m_pLeft;                        // +0x28 the active chain left of the junction
        CChain *m_pRight;                       // +0x30
        CScanner *m_pScanner;                   // +0x38
        CClassifier *m_pClassifier;             // +0x40
        CIntersectionPool *m_pIntersectionPool; // +0x48
    };
    static_assert(sizeof(CJunction) == 0x50, "CJunction layout");

    // ---- CScanner ----------------------------------------------------------------------------------------------

    CScanner(double rTolerance);
    ~CScanner() override;

    HRESULT StartFigure(const GpPointR &pt) override;               // +0x08
    HRESULT AddLine(const GpPointR &pt) override;                   // +0x10
    void SetCurrentVertexSmooth(bool fSmooth) override;             // +0x18
    void SetStrokeState(bool fStroked) override;                    // +0x20 (the folded no-op)
    HRESULT EndFigure(bool fClosed) override;                       // +0x28
    void SetFillMode(MilFillMode::Enum fillMode) override;          // +0x30
    virtual HRESULT ProcessTheJunction() = 0;                       // +0x38
    virtual HRESULT ProcessCurrentVertex(CChain *pChain) = 0;       // +0x40

    HRESULT SetWorkspaceTransform(const CMilRectF &rcBounds, bool &fEmpty);
    HRESULT Scan();

protected:
    HRESULT MoveOn();
    HRESULT Activate(CChain *pChain);
    HRESULT ProcessCandidate(CChain *pChain);
    void InsertCandidate(CChain *pChain);
    void TerminateBatch(CChain *pFirst, CChain *pLast);
    void ActivateBatch(CChain *pFirst, CChain *pLast, CChain *pLeft, CChain *pRight);
    CChain *GrabInactiveCoincidentChain(const CVertex *pVertex);

    HRESULT SplitAtIntersections(CChain *pFirst, CChain *pLast, CChain *pLeft, CChain *pRight);
    HRESULT SplitAtCoincidentIntersection(CChain *pChain);
    HRESULT SplitNeighbor(CChain *pChain, CChain *pNeighbor, bool &fCoincident);
    HRESULT SplitPairAtIntersection(CChain *pLeft, CChain *pRight);
    HRESULT SplitCandidate(CChain *pChain, const CIntersectionResult &result);
    HRESULT SplitChainAtIntersection(CChain *pChain, const CIntersectionResult &result);
    HRESULT SplitChainAtCurrentEdgeTip(CChain *pChain);
    HRESULT SplitChainAtIncidentVertex(CChain *pChain, const CVertex *pVertex);
    HRESULT SplitCoincidentChainsLeftOf(CChain *pChain);
    HRESULT SplitCoincidentChainsRightOf(CChain *pChain);

public:
    CChainList m_chains;                    // +0x008
    CActiveList m_active;                   // +0x0E8
    CJunction m_junction;                   // +0x0F0
    CHeap<CCandidateChain, 6> m_candidates; // +0x140
    CClassifier m_classifier;               // +0x198
    CIntersectionPool m_intersections;      // +0x1A0
    GpPointR m_ptLastInput;                 // +0x1C0 the last point given to StartFigure / AddLine (unsnapped)
    double m_rTolerance;                    // +0x1D0 the constructor's argument (not read by the scanner)
    double m_rCenterX;                      // +0x1D8 workspace: grid = (pt - center) * scale
    double m_rCenterY;                      // +0x1E0
    double m_rScale;                        // +0x1E8
    double m_rInverseScale;                 // +0x1F0
    bool m_fUnused;                         // +0x1F8 (cleared by the constructor, not read)
    bool m_fDone;                           // +0x1F9
};
static_assert(offsetof(CScanner, m_chains) == 0x08, "CScanner layout");
static_assert(offsetof(CScanner, m_active) == 0xE8, "CScanner layout");
static_assert(offsetof(CScanner, m_junction) == 0xF0, "CScanner layout");
static_assert(offsetof(CScanner, m_candidates) == 0x140, "CScanner layout");
static_assert(offsetof(CScanner, m_classifier) == 0x198, "CScanner layout");
static_assert(offsetof(CScanner, m_intersections) == 0x1A0, "CScanner layout");
static_assert(offsetof(CScanner, m_rTolerance) == 0x1D0, "CScanner layout");
static_assert(offsetof(CScanner, m_fDone) == 0x1F9, "CScanner layout");
static_assert(sizeof(CScanner) == 0x200, "CScanner layout");
