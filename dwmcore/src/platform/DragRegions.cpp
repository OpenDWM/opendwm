// PORT10: DirectComposition's drag regions for the Master Input Thread's hit test (DragRegions.h).

#include "platform/DragRegions.h"

#include <math.h>
#include <stdlib.h>

#include "CComposition.h"
#include "CMILMatrix.h"
#include "CMilGeometryDuce.h"
#include "CMilHoverPointerSourceDuce.h"
#include "CMilInteractionDuce.h"
#include "CMilPrimitiveGroupDuce.h"
#include "CMilVisual.h"
#include "CWindowManager.h"
#include "CWindowNode.h"
#include "DynArray.h"
#include "Matrix3D.h"
#include "platform/Log.h"
#include "platform/MitInput.h"
#include "platform/Platform.h"

namespace
{
// One visual with content, on screen.
struct Entry
{
    double rgInverse[9];    // the screen to the content's space, a homography: (x, y, 1) -> (u, v, w), then u/w, v/w
    CMilRectF rcContent;    // in the content's space
    CMilRectF rcClip;       // on screen: the bounds of its clips and its ancestors'
    int iNode;              // its nearest interaction, or -1
    PrimitiveBuffer::HitShapes *pShapes;    // a primitive group's, held: where in rcContent it is hit; nullptr: all of it
};

struct Sink
{
    HANDLE hSink;           // the interaction's (CloseSink removes the snapshot before it closes)
    float rgTransform[16];  // its visual's space to the screen; 0: not on screen
};

// An interaction's visual.
struct Node
{
    int iParent;            // the nearest interaction above, or -1
    int iSink;              // its sink, or -1
    UINT mouseFlags;        // MilInteractionMouse: what of the mouse goes to its sink's window
    UINT id;                // a tracker listens to it; 0: none
    UINT rgFlags[MilInteractionInput::Count];
    UINT pointerQueues;     // which of touch and pen its sink has a queue for (1 << MilInteractionInput)
    double rgInverse[9];    // the group's space to the visual's
    CMILMatrix world;       // the visual's space to the group's
    UINT iGroup;
    HoverPoint *pHover;     // held; nullptr: none
    CMilRectF rcHover;      // with pHover, in the group's space: the visual's bounds
    UINT iFirstEntry;       // with pHover: its first entry, or the next one behind it
};

// A top-level window's entries, front to back. Entries are stored in pRoot's parent space so pure moves of ancestors
// above pRoot only update rgInvParent and rcParentClip without re-walking the visual subtree.
struct Group
{
    HWND hwndRoot;
    CMilVisual *pRoot;          // composition thread only: validated via FindRoot(pLinkVisual)
    CMilVisual *pLinkVisual;    // composition thread only: an interaction visual in this group
    double rgInvParent[9];      // screen -> pRoot's parent space homography
    CMILMatrix parentWorld;     // pRoot's parent space -> screen
    CMilRectF rcParentClip;     // on screen: clips of ancestors strictly above pRoot
    UINT iFirst;
    UINT cEntries;
};

// A top-level window and where it shows something: a window without a redirection bitmap may show little of itself.
struct Window
{
    HWND hwnd;
    CMilRectF rcShown;          // on screen: the bounds the render pass gave its node; empty: nowhere
};

struct Snapshot
{
    DynArray<Window> windows;   // with a hover pointer source in the snapshot (SetWindows)
    DynArray<Entry> entries;
    DynArray<Sink> sinks;
    DynArray<Node> nodes;
    DynArray<Group> groups;

    void Clear()
    {
        for (UINT i = 0; i < entries.GetCount(); ++i)
        {
            if (entries[i].pShapes)
                entries[i].pShapes->Release();
        }
        for (UINT i = 0; i < nodes.GetCount(); ++i)
        {
            if (nodes[i].pHover)
                nodes[i].pHover->Release();
        }
        windows.Reset(false);
        entries.Reset(false);
        sinks.Reset(false);
        nodes.Reset(false);
        groups.Reset(false);
    }
};

// The input thread reads s_rgSnapshots[s_iFront] under s_lock; the composition thread builds the other one, then swaps.
SRWLOCK s_lock = SRWLOCK_INIT;
Snapshot s_rgSnapshots[2];
int s_iFront = 0;
volatile LONG s_fAny = 0;               // the front snapshot has a group

// The composition thread's.
CComposition *s_pComposition = nullptr; // whose interactions the front snapshot has
UINT s_generation = ~0u;                // CMilInteractionDuce's when it was built
volatile LONG s_fTreeDirty = 1;         // a CWindowNode or descendant changed since the last full Build

// An interaction, while one snapshot is built.
struct Link
{
    CMilInteractionDuce *pInteraction;
    CMilVisual *pVisual;
    int iSink;
};
const UINT c_maxRootUpdates = 64;
const UINT c_maxDepth = 256;

struct Builder
{
    Snapshot *pSnapshot;
    CComposition *pComposition;
    DynArray<Link> links;       // in the order the interactions were made
    DynArray<Link> byVisual;    // the same, sorted by pVisual: a visual has one interaction at most
    bool fFailed;
};

int __cdecl CompareLinks(const void *p1, const void *p2)
{
    const CMilVisual *pVisual1 = static_cast<const Link *>(p1)->pVisual;
    const CMilVisual *pVisual2 = static_cast<const Link *>(p2)->pVisual;
    return pVisual1 < pVisual2 ? -1 : pVisual1 > pVisual2;
}

const Link *FindLink(const Builder *pBuilder, CMilVisual *pVisual)
{
    const Link key = {nullptr, pVisual};
    return static_cast<const Link *>(bsearch(&key, pBuilder->byVisual.GetDataBuffer(), pBuilder->byVisual.GetCount(),
                                             sizeof(Link), CompareLinks));
}

// The visual's space to its parent's, as the render pass walks it (CMilVisual::GetTransform3D, its offset, a transform
// parent's correction: platform/DCompDump.cpp's LocalMatrix).
void LocalMatrix(CMilVisual *pVisual, CMILMatrix *pMatrix)
{
    if (FAILED(pVisual->GetTransform3D(pMatrix)))
        pMatrix->SetToIdentity();
    CMILMatrix offset;
    pVisual->GetOffset3D(&offset);
    pMatrix->Multiply(offset);
    CMILMatrix correction;
    if (pVisual->GetTransformParentCorrection(nullptr, &correction))
        pMatrix->Multiply(correction);
}

// The screen to a visual's plane z = 0 under world (row vectors: X = x m0 + y m4 + m12, Y = x m1 + y m5 + m13,
// W = x m3 + y m7 + m15): the adjugate of that 3x3 map, as the division by w makes its determinant's scale irrelevant.
// False when the plane is seen edge on.
bool InvertPlane(const CMILMatrix &world, double *pInverse)
{
    const float *m = world.m;
    double a = m[0], b = m[4], c = m[12];
    double d = m[1], e = m[5], f = m[13];
    double g = m[3], h = m[7], i = m[15];
    double A = e * i - f * h, B = c * h - b * i, C = b * f - c * e;
    double D = f * g - d * i, E = a * i - c * g, F = c * d - a * f;
    double G = d * h - e * g, H = b * g - a * h, I = a * e - b * d;
    double det = a * A + b * D + c * G;
    if (!(fabs(det) > 1e-12))
        return false;
    // Scaled so that w is positive in front of the eye whatever the determinant's sign.
    double s = det > 0 ? 1.0 : -1.0;
    pInverse[0] = A * s; pInverse[1] = B * s; pInverse[2] = C * s;
    pInverse[3] = D * s; pInverse[4] = E * s; pInverse[5] = F * s;
    pInverse[6] = G * s; pInverse[7] = H * s; pInverse[8] = I * s;
    return true;
}

bool Contains(const CMilRectF &rc, double x, double y)
{
    return x >= rc.left && x < rc.right && y >= rc.top && y < rc.bottom;
}

// Takes pShapes' reference.
void AddEntry(Builder *pBuilder, const CMILMatrix &world, const CMilRectF &rcContent, const CMilRectF &rcClip, int iNode,
              PrimitiveBuffer::HitShapes *pShapes = nullptr)
{
    Entry entry;
    if (rcContent.IsEmpty() || !InvertPlane(world, entry.rgInverse))
    {
        if (pShapes)
            pShapes->Release();
        return;
    }
    entry.rcContent = rcContent;
    entry.rcClip = rcClip;
    entry.iNode = iNode;
    entry.pShapes = pShapes;
    if (FAILED(pBuilder->pSnapshot->entries.Add(entry)))
    {
        if (pShapes)
            pShapes->Release();
        pBuilder->fFailed = true;
    }
}

// Intersects *prcClip with the bounds on screen of the visual's clip, in its space under world.
void IntersectClip(CMilVisual *pVisual, const CMILMatrix &world, CMilRectF *prcClip)
{
    if (!pVisual->m_pClip)
        return;
    pVisual->PrepareClipForLayout();
    CMilRectF rcLocal;
    if (FAILED(pVisual->m_pClip->GetBoundsSafe(&rcLocal)))
        return;
    CMilRectF rcScreen;
    Matrix3D::TransformBounds(world, rcLocal, &rcScreen);
    prcClip->Intersect(rcScreen);
}

// Hidden, transparent for input, or at opacity 0 (DragRegions.h), with 19041's threshold.
bool IsPassedOver(CMilVisual *pVisual)
{
    return (pVisual->m_options & (MilVisualOptions::Hidden | MilVisualOptions::TransparentForInput)) != 0 ||
           !(pVisual->GetRenderOpacity() >= 1.1920929e-6);
}

// The link's visual under world, its parent's under parentWorld: its node, or -1.
int AddNode(Builder *pBuilder, const Link &link, const CMILMatrix &world, const CMILMatrix &parentWorld,
            const CMilRectF &rcClip, int iParent)
{
    Node node = {iParent, link.iSink, link.pInteraction->GetMouseFlags(),
                 link.pInteraction->IsTracked() ? link.pInteraction->GetId() : 0};
    node.world = world;
    for (UINT input = 0; input < ARRAYSIZE(node.rgFlags); ++input)
        node.rgFlags[input] = link.pInteraction->GetInputFlags(input);
    node.pointerQueues = link.pInteraction->GetPointerQueues();
    const bool fPlane = InvertPlane(world, node.rgInverse);
    if (!fPlane)
        node.id = 0;
    node.iGroup = pBuilder->pSnapshot->groups.GetCount();
    const CMilHoverPointerSourceDuce *pSource = fPlane ? link.pInteraction->GetHoverSource() : nullptr;
    node.pHover = pSource ? pSource->GetPoint() : nullptr;
    if (node.pHover)
    {
        node.pHover->AddRef();
        Matrix3D::TransformBounds(parentWorld, link.pVisual->m_rcBounds, &node.rcHover);
        node.rcHover.Intersect(rcClip);
        node.iFirstEntry = pBuilder->pSnapshot->entries.GetCount();
    }
    if (FAILED(pBuilder->pSnapshot->nodes.Add(node)))
    {
        if (node.pHover)
            node.pHover->Release();
        pBuilder->fFailed = true;
        return -1;
    }
    return static_cast<int>(pBuilder->pSnapshot->nodes.GetCount() - 1);
}

// The visual and its children, front to back: its children from the topmost, then its own content, behind them.
void Walk(Builder *pBuilder, CMilVisual *pVisual, const CMILMatrix &parentWorld, const CMilRectF &rcParentClip,
          int iNode, UINT depth)
{
    if (!pVisual || IsPassedOver(pVisual) || depth > c_maxDepth || pBuilder->fFailed)
        return;
    CMILMatrix world;
    LocalMatrix(pVisual, &world);
    world.Multiply(parentWorld);
    CMilRectF rcClip = rcParentClip;
    IntersectClip(pVisual, world, &rcClip);
    if (rcClip.IsEmpty())
        return;
    if (const Link *pLink = FindLink(pBuilder, pVisual))
        iNode = AddNode(pBuilder, *pLink, world, parentWorld, rcClip, iNode);

    for (SIZE_T i = pVisual->m_children.GetCount(); i > 0; --i)
        Walk(pBuilder, pVisual->m_children[i - 1], world, rcClip, iNode, depth + 1);

    const bool fWindowNode = pVisual->IsOfType(TYPE_WINDOWNODE);
    if (!fWindowNode && !pVisual->m_pContent)
        return;
    if (!fWindowNode && pVisual->m_pContent->IsOfType(TYPE_DCOMPCONTENT) &&
        !pVisual->m_pContent->IsOfType(TYPE_HWNDBITMAP))
    {
        // DirectComposition's content measures itself (CMilVisual::GetContentBounds needs no bounder for it); a
        // primitive group is hit only where its hit-test shapes lie.
        CMilRectF rcContent;
        bool fBlur = false;
        if (FAILED(pVisual->GetContentBounds(nullptr, &rcContent, &fBlur)))
            return;
        PrimitiveBuffer::HitShapes *pShapes = nullptr;
        if (pVisual->m_pContent->IsOfType(TYPE_PRIMITIVEGROUP))
        {
            pShapes = static_cast<CMilPrimitiveGroupDuce *>(pVisual->m_pContent)->GetHitShapes();
            if (!pShapes)
                return;
        }
        AddEntry(pBuilder, world, rcContent, rcClip, iNode, pShapes);
        return;
    }
    // A window node, render data or a window's bitmap: the bounds the render pass gave it and its children, in its
    // parent's space (measuring them changes their state or runs a pre-compute pass).
    AddEntry(pBuilder, parentWorld, pVisual->m_rcBounds, rcParentClip, iNode);
}

// The top-level window node of pVisual's tree, and its parent's space to the screen and the clip of its ancestors; false
// when there is none, or an ancestor hides it.
bool FindRoot(CMilVisual *pVisual, CMilVisual **ppRoot, CMILMatrix *pParentWorld, CMilRectF *prcClip)
{
    CMilVisual *rgChain[c_maxDepth];
    UINT cChain = 0;
    CMilVisual *pRoot = nullptr;
    UINT iRoot = 0;
    for (CMilVisual *p = pVisual; p; p = p->GetParent())
    {
        if (cChain == c_maxDepth)
            return false;
        if (p->IsOfType(TYPE_WINDOWNODE))
        {
            pRoot = p;
            iRoot = cChain;
        }
        rgChain[cChain++] = p;
    }
    if (!pRoot)
        return false;
    // From the top down to the root's parent.
    pParentWorld->SetToIdentity();
    *prcClip = CMilRectF::sc_rcInfinite;
    for (UINT i = cChain; i > iRoot + 1; --i)
    {
        CMilVisual *p = rgChain[i - 1];
        if (IsPassedOver(p))
            return false;
        CMILMatrix world;
        LocalMatrix(p, &world);
        world.Multiply(*pParentWorld);
        *pParentWorld = world;
        IntersectClip(p, world, prcClip);
    }
    *ppRoot = pRoot;
    return !prcClip->IsEmpty();
}

// The input at its visual matters to a tracker or a hover pointer source.
bool TakesInput(const CMilInteractionDuce *p)
{
    return p->IsTracked() || p->GetHoverSource();
}

// An interaction the mouse goes to, or one of those.
bool HasRegion(const CMilInteractionDuce *p, const CComposition *pComposition)
{
    return p->GetComposition() == pComposition && (p->TakesMouse() || TakesInput(p));
}

// The link's top-level window: its sink's, or for a hover pointer source without a sink that of its window node pRoot
// (nullptr for a clone, which has no window). 19041's Start has its sink on the target of a child window without a
// sprite, which is in no window node's tree, and its hover pointer sources in its own window's.
HWND GetTopWindow(const Link &link, const CMilVisual *pRoot)
{
    if (link.iSink >= 0)
        return link.pInteraction->GetRootWindow();
    return link.pInteraction->GetHoverSource()
               ? GetAncestor(reinterpret_cast<HWND>(static_cast<const CWindowNode *>(pRoot)->m_hostKey), GA_ROOT)
               : nullptr;
}

// Builds pBuilder->pSnapshot: a group for each top-level window node with an interaction the mouse goes to, the sink of
// one that takes input, or a hover pointer source.
void Build(Builder *pBuilder)
{
    Snapshot *pSnapshot = pBuilder->pSnapshot;
    bool fTaken = false;
    for (CMilInteractionDuce *p = CMilInteractionDuce::GetFirst(); p; p = p->GetNext())
        fTaken = fTaken || (p->GetComposition() == pBuilder->pComposition && TakesInput(p));
    for (CMilInteractionDuce *p = CMilInteractionDuce::GetFirst(); p; p = p->GetNext())
    {
        const bool fSink = p->HasSink() && (fTaken || p->TakesMouse());
        if (p->GetComposition() != pBuilder->pComposition || !p->GetVisual() || (!fSink && !TakesInput(p)))
            continue;
        Sink sink = {p->GetSink()};
        const Link link = {p, p->GetVisual(), fSink ? static_cast<int>(pSnapshot->sinks.GetCount()) : -1};
        if ((fSink && FAILED(pSnapshot->sinks.Add(sink))) || FAILED(pBuilder->links.Add(link)) ||
            FAILED(pBuilder->byVisual.Add(link)))
        {
            pBuilder->fFailed = true;
            return;
        }
    }
    qsort(pBuilder->byVisual.GetDataBuffer(), pBuilder->byVisual.GetCount(), sizeof(Link), CompareLinks);

    // Each window node once, with the top-level window of its first interaction.
    DynArray<CMilVisual *> roots;
    for (UINT i = 0; i < pBuilder->links.GetCount() && !pBuilder->fFailed; ++i)
    {
        CMilVisual *pRoot;
        CMILMatrix parentWorld;
        CMilRectF rcClip;
        const Link &link = pBuilder->links[i];
        if (!FindRoot(link.pVisual, &pRoot, &parentWorld, &rcClip))
            continue;
        const HWND hwndRoot = roots.Find(pRoot) < roots.GetCount() ? nullptr : GetTopWindow(link, pRoot);
        if (!hwndRoot)
            continue;
        if (FAILED(roots.Add(pRoot)))
        {
            pBuilder->fFailed = true;
            return;
        }
        Group group = {};
        group.hwndRoot = hwndRoot;
        group.pRoot = pRoot;
        group.pLinkVisual = link.pVisual;
        if (!InvertPlane(parentWorld, group.rgInvParent))
            continue;
        group.parentWorld = parentWorld;
        group.rcParentClip = rcClip;
        group.iFirst = pSnapshot->entries.GetCount();
        const UINT iFirstNode = pSnapshot->nodes.GetCount();
        CMILMatrix matIdentity;
        matIdentity.SetToIdentity();
        Walk(pBuilder, pRoot, matIdentity, CMilRectF::sc_rcInfinite, -1, 0);
        group.cEntries = pSnapshot->entries.GetCount() - group.iFirst;
        if (group.cEntries && FAILED(pSnapshot->groups.Add(group)))
            pBuilder->fFailed = true;
        while (!group.cEntries && pSnapshot->nodes.GetCount() > iFirstNode)
        {
            const UINT iLast = pSnapshot->nodes.GetCount() - 1;
            if (pSnapshot->nodes[iLast].pHover)
                pSnapshot->nodes[iLast].pHover->Release();
            pSnapshot->nodes.RemoveAt(iLast);
        }
    }
}

// Where pComposition's top-level windows show something, if a hover pointer source is to hear of it.
void SetWindows(Snapshot *pSnapshot, const CComposition *pComposition)
{
    pSnapshot->windows.Reset(false);
    bool fHover = false;
    for (UINT i = 0; i < pSnapshot->nodes.GetCount(); ++i)
        fHover = fHover || pSnapshot->nodes[i].pHover;
    if (!fHover)
        return;
    const auto &entries = pComposition->m_pWindowManager->m_entries;
    for (UINT i = 0; i < entries.GetCount(); ++i)
    {
        CWindowNode *pNode = entries[i]->m_pNode;
        CMilVisual *pRoot;
        CMILMatrix parentWorld;
        CMilRectF rcClip;
        if (!pNode)
            continue;
        Window window = {reinterpret_cast<HWND>(pNode->m_hostKey)};
        if (FindRoot(pNode, &pRoot, &parentWorld, &rcClip))
        {
            if (pRoot != pNode)
                continue;               // a child window's
            Matrix3D::TransformBounds(parentWorld, pNode->m_rcBounds, &window.rcShown);
            window.rcShown.Intersect(rcClip);
        }
        if (FAILED(pSnapshot->windows.Add(window)))
            return;
    }
}

// win32u's NtUpdateInputSinkTransforms (19041 win32kbase 0x1C0002270; the DWM's only).
struct InputSinkTransform
{
    HANDLE hSink;
    HANDLE hParentSink;     // the kernel does not read it
    float rgTransform[16];
};
static_assert(sizeof(InputSinkTransform) == 80, "InputSinkTransform");
typedef LONG(WINAPI *PFN_UpdateInputSinkTransforms)(const InputSinkTransform *pTransforms, UINT cTransforms);

typedef DynArray<InputSinkTransform> ChangedTransforms;

// The transforms of pSnapshot's sinks, and in *pChanged those that before, the last snapshot, has not or otherwise.
void SetSinkTransforms(Snapshot *pSnapshot, const Snapshot &before, ChangedTransforms *pChanged)
{
    for (UINT i = 0; i < pSnapshot->nodes.GetCount(); ++i)
    {
        const Node &node = pSnapshot->nodes[i];
        if (node.iSink < 0)
            continue;
        CMILMatrix world = node.world;
        world.Multiply(pSnapshot->groups[node.iGroup].parentWorld);
        Sink &sink = pSnapshot->sinks[node.iSink];
        bool fKnown = false;
        for (UINT j = 0; j < before.sinks.GetCount() && !fKnown; ++j)
        {
            fKnown = before.sinks[j].hSink == sink.hSink &&
                     !memcmp(before.sinks[j].rgTransform, world.m, sizeof(sink.rgTransform));
        }
        memcpy(sink.rgTransform, world.m, sizeof(sink.rgTransform));
        if (fKnown)
            continue;
        InputSinkTransform changed = {sink.hSink};
        memcpy(changed.rgTransform, sink.rgTransform, sizeof(changed.rgTransform));
        pChanged->Add(changed);
    }
}

// win32k gives a sink's window the pointer's position by the transform the sink holds when the input arrives (win32kfull
// InputTransform::OnInput 0x1C000C5BC), whatever the hit test said. 19041's dwmcore sets it in its pre-compute pass
// (CPreComputeContext::PreCompute 0x18008D5A0). On the composition thread, which closes the sinks too; without s_lock.
void SendSinkTransforms(const ChangedTransforms &changed)
{
    PFN_UpdateInputSinkTransforms pfn = PLATFORM_CALL(UpdateInputSinkTransforms, PFN_UpdateInputSinkTransforms);
    if (!changed.GetCount() || !pfn)
        return;
    const LONG status = pfn(changed.GetDataBuffer(), changed.GetCount());
    if (status < 0)
        PlatformLog::Write(L"drag regions: %u sink transforms refused (0x%08X)", changed.GetCount(), status);
}

void Publish(int iFront, CComposition *pComposition)
{
    AcquireSRWLockExclusive(&s_lock);
    s_iFront = iFront;
    InterlockedExchange(&s_fAny, s_rgSnapshots[iFront].groups.GetCount() ? 1 : 0);
    ReleaseSRWLockExclusive(&s_lock);
    s_pComposition = s_fAny ? pComposition : nullptr;
}

// (x, y) through a homography; false: behind the eye.
bool Project(const double *r, double x, double y, double *pu, double *pv)
{
    const double w = r[6] * x + r[7] * y + r[8];
    if (!(w > 1e-12))
        return false;
    *pu = (r[0] * x + r[1] * y + r[2]) / w;
    *pv = (r[3] * x + r[4] * y + r[5]) / w;
    return true;
}

// The front-most content at pt, or -1. With s_lock.
int FindEntry(const Snapshot &snapshot, HWND hwndTop, POINT pt)
{
    const double x = pt.x;
    const double y = pt.y;
    for (UINT g = 0; g < snapshot.groups.GetCount(); ++g)
    {
        const Group &group = snapshot.groups[g];
        double rx, ry;
        if (group.hwndRoot != hwndTop || !Contains(group.rcParentClip, x, y) ||
            !Project(group.rgInvParent, x, y, &rx, &ry))
            continue;
        for (UINT i = group.iFirst; i < group.iFirst + group.cEntries; ++i)
        {
            const Entry &e = snapshot.entries[i];
            double u, v;
            if (Contains(e.rcClip, rx, ry) && Project(e.rgInverse, rx, ry, &u, &v) && Contains(e.rcContent, u, v) &&
                (!e.pShapes || e.pShapes->Contains(static_cast<float>(u), static_cast<float>(v))))
                return static_cast<int>(i);
        }
    }
    return -1;
}

// The interaction nearest to it, or -1. With s_lock.
int FindNode(const Snapshot &snapshot, HWND hwndTop, POINT pt)
{
    const int iEntry = FindEntry(snapshot, hwndTop, pt);
    return iEntry >= 0 ? snapshot.entries[iEntry].iNode : -1;
}

// The nearest node with a sink from a node up, or -1. With s_lock.
int FindSinkNode(const Snapshot &snapshot, int iNode)
{
    while (iNode >= 0 && snapshot.nodes[iNode].iSink < 0)
        iNode = snapshot.nodes[iNode].iParent;
    return iNode;
}

HANDLE Duplicate(HANDLE hSink)
{
    HANDLE h = nullptr;
    return DuplicateHandle(GetCurrentProcess(), hSink, GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS)
               ? h
               : nullptr;
}

// The input goes through the node's sink, in its visual's space. False: no memory for the handle. With s_lock.
bool SetTarget(const Snapshot &snapshot, int iNode, MilInputTarget *pTarget)
{
    const Node &node = snapshot.nodes[iNode];
    const Sink &sink = snapshot.sinks[node.iSink];
    pTarget->hSink = Duplicate(sink.hSink);
    if (!pTarget->hSink)
        return false;
    pTarget->hwnd = snapshot.groups[node.iGroup].hwndRoot;
    memcpy(pTarget->rgTransform, sink.rgTransform, sizeof(pTarget->rgTransform));
    return true;
}

int FindNodeById(const Snapshot &snapshot, UINT id)
{
    for (UINT i = 0; id && i < snapshot.nodes.GetCount(); ++i)
    {
        if (snapshot.nodes[i].id == id)
            return static_cast<int>(i);
    }
    return -1;
}
}

void DragRegions::NoteVisualChanged(CMilVisual *pVisual)
{
    if (!s_fAny || s_fTreeDirty)
        return;
    for (CMilVisual *p = pVisual; p; p = p->GetParent())
    {
        if (p->IsOfType(TYPE_WINDOWNODE))
        {
            InterlockedExchange(&s_fTreeDirty, 1);
            return;
        }
    }
}

void DragRegions::Update(CComposition *pComposition, bool fPresented)
{
    UINT generation = CMilInteractionDuce::GetGeneration();
    if (!fPresented && generation == s_generation)
        return;
    bool fAny = false;
    for (CMilInteractionDuce *p = CMilInteractionDuce::GetFirst(); p && !fAny; p = p->GetNext())
        fAny = HasRegion(p, pComposition);
    // Another composition's snapshot stays; this one's empty one is published once.
    if (!fAny && (s_pComposition != pComposition || !s_fAny))
    {
        s_generation = generation;
        return;
    }

    // Fast path: interactions and every CWindowNode subtree are unchanged (e.g. dragging a top-level window whose
    // CTopLevelWindow visual offset moved). Refresh only the root parent transforms and ancestor clips in O(groups).
    if (fAny && generation == s_generation && s_pComposition == pComposition && s_fAny && !s_fTreeDirty)
    {
        Snapshot &front = s_rgSnapshots[s_iFront];
        const UINT cGroups = front.groups.GetCount();
        if (cGroups > 0 && cGroups <= c_maxRootUpdates)
        {
            struct RootUpdate
            {
                double rgInvParent[9];
                CMILMatrix parentWorld;
                CMilRectF rcParentClip;
            };
            RootUpdate rgUpdates[c_maxRootUpdates];
            bool fAllMatched = true;
            for (UINT g = 0; g < cGroups; ++g)
            {
                CMilVisual *pRoot = nullptr;
                CMILMatrix &parentWorld = rgUpdates[g].parentWorld;
                CMilRectF rcClip;
                if (!FindRoot(front.groups[g].pLinkVisual, &pRoot, &parentWorld, &rcClip) ||
                    pRoot != front.groups[g].pRoot ||
                    !InvertPlane(parentWorld, rgUpdates[g].rgInvParent))
                {
                    fAllMatched = false;
                    break;
                }
                rgUpdates[g].rcParentClip = rcClip;
            }
            if (fAllMatched)
            {
                ChangedTransforms changed;
                AcquireSRWLockExclusive(&s_lock);
                for (UINT g = 0; g < cGroups; ++g)
                {
                    memcpy(front.groups[g].rgInvParent, rgUpdates[g].rgInvParent, sizeof(rgUpdates[g].rgInvParent));
                    front.groups[g].parentWorld = rgUpdates[g].parentWorld;
                    front.groups[g].rcParentClip = rgUpdates[g].rcParentClip;
                }
                SetSinkTransforms(&front, front, &changed);
                SetWindows(&front, pComposition);
                ReleaseSRWLockExclusive(&s_lock);
                SendSinkTransforms(changed);
                return;
            }
        }
    }

    s_generation = generation;
    InterlockedExchange(&s_fTreeDirty, 0);

    int iBack = 1 - s_iFront;
    Builder builder;
    builder.pSnapshot = &s_rgSnapshots[iBack];
    builder.pComposition = pComposition;
    builder.fFailed = false;
    builder.pSnapshot->Clear();
    if (fAny)
    {
        Build(&builder);
        SetWindows(builder.pSnapshot, pComposition);
    }
    if (builder.fFailed)
        builder.pSnapshot->Clear();
    ChangedTransforms changed;
    SetSinkTransforms(builder.pSnapshot, s_rgSnapshots[s_iFront], &changed);
    Publish(iBack, pComposition);
    SendSinkTransforms(changed);
}

// 19041's CHitTestContext::HitTestPoint (0x18004E624) and EvaluateHitTestAttributesAndInputType (0x18004ED64) for the
// mouse: 0x100 is asked of the interaction for a button going down, 0x400 for the rest.
bool DragRegions::HitTestMouse(HWND hwndTop, POINT pt, bool fButtonDown, MilInputTarget *pTarget)
{
    *pTarget = {};
    if (!s_fAny || !hwndTop)
        return false;
    const UINT flag = fButtonDown ? MilInteractionMouse::ButtonDown : MilInteractionMouse::Move;
    AcquireSRWLockShared(&s_lock);
    const Snapshot &snapshot = s_rgSnapshots[s_iFront];
    int iNode = FindNode(snapshot, hwndTop, pt);
    while (iNode >= 0 && !(snapshot.nodes[iNode].iSink >= 0 && (snapshot.nodes[iNode].mouseFlags & flag)))
        iNode = snapshot.nodes[iNode].iParent;
    const bool fHit = iNode >= 0 && SetTarget(snapshot, iNode, pTarget);
    ReleaseSRWLockShared(&s_lock);
    return fHit;
}

// 19041's CHitTestContext::HitTestPoint (0x18004E624), EvaluateHitTestAttributesAndInputType (0x18004ED64),
// InteractionMatchesHitTest (0x18004EA80), and AdjustInputTypeForInteraction (0x18004EAC8): to an interaction that does
// nothing with the wheel, the wheel is the mouse's, and goes to its sink's window if its mouse flags have the direction.
// A contact no tracker takes goes to the nearest sink with a queue for it (CInputSinkStruct::GetInputQueueType
// 0x180018840; a drag region's has the mouse's only), if an interaction there or around is configured for the input
// (SupportsPointerType 0x1800C9700).
bool DragRegions::HitTestInteraction(HWND hwndTop, POINT pt, DWORD pointerType, DWORD attributes,
                                     MilInputTarget *pTarget)
{
    enum { Touch = 2, Pen = 3, Mouse = 4 };         // win32k's pointer types, and its attributes
    enum { Wheel = 0x1, WheelIncreasing = 0x2, WheelHorizontal = 0x4, ControlDown = 0x100 };
    *pTarget = {};
    if (!s_fAny || !hwndTop)
        return false;
    UINT input, flags = ~0u;
    if (attributes & Wheel)
    {
        input = MilInteractionInput::MouseWheel;
        const UINT direction = attributes & WheelIncreasing ? 0x15 : 0x2A;
        flags = direction & (attributes & WheelHorizontal ? MilInteractionInput::PositionX
                             : attributes & ControlDown   ? MilInteractionInput::Scale
                                                          : MilInteractionInput::PositionY);
    }
    else if (pointerType == Touch || pointerType == Pen)
        input = pointerType == Touch ? MilInteractionInput::Touch : MilInteractionInput::Pen;
    else
        return false;

    AcquireSRWLockShared(&s_lock);
    const Snapshot &snapshot = s_rgSnapshots[s_iFront];
    const int iTop = FindNode(snapshot, hwndTop, pt);
    int iNode = iTop;
    bool fTracked = false;
    for (; iNode >= 0; iNode = snapshot.nodes[iNode].iParent)
    {
        const Node &node = snapshot.nodes[iNode];
        fTracked = node.id && (node.rgFlags[input] & flags);
        if (fTracked || (input == MilInteractionInput::MouseWheel && node.iSink >= 0 && (node.mouseFlags & flags)))
            break;
    }
    int iSinkNode = fTracked ? FindSinkNode(snapshot, iTop) : iNode;
    if (!fTracked && input != MilInteractionInput::MouseWheel)
    {
        bool fSupported = false;
        for (iNode = iTop; iNode >= 0 && !(iSinkNode >= 0 && fSupported); iNode = snapshot.nodes[iNode].iParent)
        {
            const Node &node = snapshot.nodes[iNode];
            fSupported = fSupported || node.rgFlags[input];
            if (iSinkNode < 0 && node.iSink >= 0 && (node.pointerQueues & (1 << input)))
                iSinkNode = iNode;
        }
        if (!fSupported)
            iSinkNode = -1;
    }
    const bool fHit = iSinkNode >= 0 && SetTarget(snapshot, iSinkNode, pTarget);
    if (fHit && fTracked)
        pTarget->id = snapshot.nodes[iNode].id;
    ReleaseSRWLockShared(&s_lock);
    return fHit;
}

bool DragRegions::GetInteractionTransform(UINT id, POINT pt, InteractionInput::Transform *pTransform)
{
    AcquireSRWLockShared(&s_lock);
    const Snapshot &snapshot = s_rgSnapshots[s_iFront];
    const int iNode = FindNodeById(snapshot, id);
    bool fDone = false;
    if (iNode >= 0)
    {
        // The point, and the ones right and below of it.
        const Node &node = snapshot.nodes[iNode];
        const double *rParent = snapshot.groups[node.iGroup].rgInvParent;
        double rgx[3], rgy[3];
        fDone = true;
        for (UINT i = 0; i < 3 && fDone; ++i)
        {
            double x, y;
            fDone = Project(rParent, pt.x + (i == 1 ? 1.0 : 0.0), pt.y + (i == 2 ? 1.0 : 0.0), &x, &y) &&
                    Project(node.rgInverse, x, y, &rgx[i], &rgy[i]);
        }
        if (fDone)
        {
            const double rgfx[] = {rgx[1] - rgx[0], rgx[2] - rgx[0]}, rgfy[] = {rgy[1] - rgy[0], rgy[2] - rgy[0]};
            *pTransform = {{rgfx[0], rgfx[1], rgx[0] - rgfx[0] * pt.x - rgfx[1] * pt.y},
                           {rgfy[0], rgfy[1], rgy[0] - rgfy[0] * pt.x - rgfy[1] * pt.y}};
        }
    }
    ReleaseSRWLockShared(&s_lock);
    return fDone;
}

bool WINAPI DragRegions::IsShownAt(HWND hwndTop, POINT pt)
{
    bool fShown = true;
    AcquireSRWLockShared(&s_lock);
    const Snapshot &snapshot = s_rgSnapshots[s_iFront];
    for (UINT i = 0; i < snapshot.windows.GetCount(); ++i)
    {
        if (snapshot.windows[i].hwnd == hwndTop)
        {
            fShown = Contains(snapshot.windows[i].rcShown, pt.x, pt.y);
            break;
        }
    }
    ReleaseSRWLockShared(&s_lock);
    return fShown;
}

// 19041's CHitTestContext::PreSubgraph (0x18009E3B0), its walk for the hover pointer sources.
void DragRegions::HitTestHover(HWND hwndTop, POINT pt)
{
    if (!s_fAny || !hwndTop)
        return;
    AcquireSRWLockShared(&s_lock);
    const Snapshot &snapshot = s_rgSnapshots[s_iFront];
    const int iFront = FindEntry(snapshot, hwndTop, pt);
    for (UINT i = 0; i < snapshot.nodes.GetCount(); ++i)
    {
        const Node &node = snapshot.nodes[i];
        if (!node.pHover || (iFront >= 0 && node.iFirstEntry > static_cast<UINT>(iFront)))
            continue;
        const Group &group = snapshot.groups[node.iGroup];
        double x, y, u, v;
        if (group.hwndRoot == hwndTop && Contains(group.rcParentClip, pt.x, pt.y) &&
            Project(group.rgInvParent, pt.x, pt.y, &x, &y) && Contains(node.rcHover, x, y) &&
            Project(node.rgInverse, x, y, &u, &v))
            node.pHover->Set(static_cast<float>(u), static_cast<float>(v));
    }
    ReleaseSRWLockShared(&s_lock);
}

HANDLE DragRegions::DuplicateInteractionSink(UINT id)
{
    AcquireSRWLockShared(&s_lock);
    const Snapshot &snapshot = s_rgSnapshots[s_iFront];
    const int iNode = FindSinkNode(snapshot, FindNodeById(snapshot, id));
    const HANDLE h = iNode >= 0 ? Duplicate(snapshot.sinks[snapshot.nodes[iNode].iSink].hSink) : nullptr;
    ReleaseSRWLockShared(&s_lock);
    return h;
}

void DragRegions::CloseSink(HANDLE hSink)
{
    AcquireSRWLockExclusive(&s_lock);
    Snapshot &front = s_rgSnapshots[s_iFront];
    for (UINT i = 0; i < front.sinks.GetCount(); ++i)
    {
        if (front.sinks[i].hSink == hSink)
        {
            front.Clear();
            InterlockedExchange(&s_fAny, 0);
            InterlockedExchange(&s_fTreeDirty, 1);
            break;
        }
    }
    ReleaseSRWLockExclusive(&s_lock);
    CloseHandle(hSink);
}

void DragRegions::Reset()
{
    AcquireSRWLockExclusive(&s_lock);
    for (Snapshot &snapshot : s_rgSnapshots)
        snapshot.Clear();
    InterlockedExchange(&s_fAny, 0);
    ReleaseSRWLockExclusive(&s_lock);
    s_pComposition = nullptr;
    s_generation = ~0u;
    InterlockedExchange(&s_fTreeDirty, 1);
}

UINT DragRegions::GetGroupCountForTests()
{
    return s_rgSnapshots[s_iFront].groups.GetCount();
}

// PORT10: OpenDWM's exports (MitInput.h), for udwm's hit test.
BOOL MilInput_HitTestMouse(HWND hwndTop, POINT pt, BOOL fButtonDown, MilInputTarget *pTarget)
{
    return DragRegions::HitTestMouse(hwndTop, pt, fButtonDown != FALSE, pTarget) ? TRUE : FALSE;
}

BOOL MilInput_HitTestInteraction(HWND hwndTop, POINT pt, DWORD pointerType, DWORD attributes, MilInputTarget *pTarget)
{
    return DragRegions::HitTestInteraction(hwndTop, pt, pointerType, attributes, pTarget) ? TRUE : FALSE;
}
