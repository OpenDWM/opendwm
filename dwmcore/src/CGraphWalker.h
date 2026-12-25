#pragma once

// docs/CGraphWalker.md: the depth-first cursor over a tree of IGraphNode, and CGraphIterator, which drives it and calls
// a sink before and after each node's children.

#include "CWatermarkStack.h"
#include "IGraphNode.h"

struct IGraphIteratorSink
{
    virtual HRESULT PreSubgraph(int *pfVisitChildren) = 0;      // +0x00
    virtual HRESULT PostSubgraph() = 0;                         // +0x08
};

class CGraphWalker
{
public:
    enum Direction
    {
        DirectionBackward = 0,          // last child first (front to back, the occlusion pass)
        DirectionEncrypt = 1,           // first child first; the PDB's name
    };

    struct CFrame
    {
        IGraphNode *pParent;    // +0x00
        UINT index;             // +0x08
    };

    explicit CGraphWalker(Direction direction);

    // The current node and its parent.
    IGraphNode *GetCurrentNode() const { return m_pNode; }
    IGraphNode *GetParentNode() const { return m_pParent; }
    // PORT10: OpenDWM (docs/dcomp-plan.md §10, "D5c, the All apps letters"): whether pNode is an ancestor of the current
    // node in this walk. A visual's transform parent counts only inside the walked tree, as 10240's stops at its tree's root.
    bool IsOnPath(const IGraphNode *pNode) const;

protected:
    void BeginWalk(IGraphNode *pRoot);
    void EndWalk();
    void Initialize();
    HRESULT GotoFirstChild(IGraphNode **ppNode);
    HRESULT GotoSibling(IGraphNode **ppNode);
    void GotoParent(IGraphNode **ppNode);

    UINT m_uReserved;                                   // +0x00
    UINT m_cDepth;                                      // +0x04
    IGraphNode *m_pNode;                                // +0x08
    IGraphNode *m_pParent;                              // +0x10
    UINT m_index;                                       // +0x18 of m_pNode in m_pParent
    Direction m_direction;                              // +0x1C
    CWatermarkStack<CFrame, 64, 2, 10> m_frames;        // +0x20
};
static_assert(sizeof(CGraphWalker) == 0x40, "CGraphWalker layout");

class CGraphIterator : public CGraphWalker
{
public:
    explicit CGraphIterator(Direction direction) : CGraphWalker(direction) {}

    HRESULT Walk(IGraphNode *pRoot, IGraphIteratorSink *pSink);
};
static_assert(sizeof(CGraphIterator) == 0x40, "CGraphIterator layout");
