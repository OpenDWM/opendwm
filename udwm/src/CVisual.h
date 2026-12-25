#pragma once

#include "CBaseObject.h"
#include "DynArrayImpl.h"
#include "milcore.h"

class CResource;
class CVisual;
class CRenderDataInstruction;
struct D2DMatrix;

// docs/VisualCollection.md: a visual's ordered child list (index 0 = bottom). Holds a reference per child and
// mirrors every change into dwmcore on the owner's visual resource (opcodes 34, 35, 36).
class VisualCollection
{
public:
    VisualCollection();
    virtual ~VisualCollection();

    // The deleting destructor frees on the process heap (it is never called: the collection is embedded).
    static void __cdecl operator delete(void *pv);

    HRESULT InsertRelative(CVisual *pChild, CVisual *pReference, bool fAfter, bool fConnect);
    HRESULT Remove(CVisual *pChild);
    HRESULT RemoveAll();

    // 0x7FF72FA14C0 VisualCollection::GetIterator: the binary walks the children with a VisualCollectionIterator
    // {collection, index = -1, two flag bytes}; /src indexes them through GetCount/GetAt instead.
    UINT GetCount() const { return m_children.GetCount(); }
    CVisual *GetAt(UINT i) const { return m_children[i]; }

private:
    friend class CVisual;
    HRESULT CompNodeReconnectChild(CVisual *pChild);
    HRESULT CompNodeDisconnectChild(CVisual *pChild);

public:
    CVisual *m_pOwner;              // +0x08 the visual this collection is embedded in
    DynArray<CVisual *> m_children; // +0x10
};
static_assert(sizeof(VisualCollection) == 0x30, "VisualCollection layout");

// CVisual::m_dirtyFlags bits handled by CVisual::ValidateVisual (bit 0 = a descendant is dirty). Higher bits
// belong to subclasses.
enum : DWORD
{
    VISUAL_DIRTY_DESCENDANT     = 0x01,
    VISUAL_DIRTY_LAYOUT         = 0x02,
    VISUAL_DIRTY_RENDERDATA     = 0x04,
    VISUAL_DIRTY_OFFSET         = 0x08,
    VISUAL_DIRTY_TRANSFORM      = 0x10,
    VISUAL_DIRTY_OPACITY        = 0x20,
    VISUAL_DIRTY_RENDEROPTIONS  = 0x40,
};

// CVisual::m_hitTestTag of a visual with no hit-test code of its own (the default). Returned to win32k it means
// "not handled" (it is HTERROR): win32k then hit-tests the window itself.
const UINT HITTEST_UNHANDLED = (UINT)-2;

// CVisual::m_stateFlags bits.
enum : BYTE
{
    VISUAL_STATE_RTLMIRRORED    = 0x01,
    VISUAL_STATE_HASTRANSFORM   = 0x02,
    VISUAL_STATE_CONNECTED      = 0x04, // connected to the parent's dwmcore node
    VISUAL_STATE_NOCLONE        = 0x08, // skipped by CloneVisualTree
    VISUAL_STATE_TOPLEVEL       = 0x10, // PORT10: set by CTopLevelWindow so MitHitTest avoids scanning m_listHead
};

// CVisual::m_renderOptions.flags bits.
enum : DWORD
{
    RENDEROPTIONS_NOPREFILTER       = 0x01,
    RENDEROPTIONS_NOTRILINEAR       = 0x02,
    RENDEROPTIONS_NOZBUFFER         = 0x04,
    RENDEROPTIONS_INTERPOLATIONMODE = 0x10,
    RENDEROPTIONS_NOANISOTROPIC     = 0x40,
};

// The 20-byte block sent with opcode 32 (render options).
struct VisualRenderOptions
{
    DWORD flags;                // +0xAC
    DWORD interpolationMode;    // +0xB0 MilBitmapInterpolationMode, valid with RENDEROPTIONS_INTERPOLATIONMODE
    DWORD reserved8;            // +0xB4 never written
    DWORD prefilterOverride;    // +0xB8 1 after DisablePrefiltering
    DWORD reserved10;           // +0xBC never written
};

// 25 floats (5x5 matrix).
struct MilColorTransform
{
    float m[25];
};

extern const MilColorTransform gMilColorTransfIdentity;

// docs/CVisual.md: the udwm side of one dwmcore visual. Property changes set dirty bits; RenderRecursive
// validates the dirty part of the tree and sends the commands.
class CVisual : public CBaseObject
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CVisual **ppVisual);
    static bool DoCanvasLayout(const SIZE &sizeParent, const MARGINS &inset, const SIZE &sizeChild, POINT *pptOffset,
                               SIZE *pSize);

    // vtable (docs/CVisual.md "Vtable"; the order is kept)
protected:
    ~CVisual() override;
    virtual HRESULT Initialize(MIL_CHANNEL__ *const pChannel);                  // 1
public:
    virtual HRESULT UpdateRenderData();                                         // 2
    virtual HRESULT ValidateVisual();                                           // 3
    virtual HRESULT ValidateVisualPostSubgraph();                               // 4 (PDB: OnGlobalTimeUpdated, folded)
    virtual HRESULT SetParent(CVisual *pParent);                                // 5
    virtual HRESULT UpdateLayout();                                             // 6
    virtual HRESULT SetSize(const SIZE *pSize);                                 // 7
    virtual void OnMouseEnter();                                                // 8
    virtual void OnMouseLeave();                                                // 9
    virtual void OnMouseLeftButton(bool fDown);                                 // 10
    virtual bool DoHitTest(const POINT &pt, CVisual **ppHit, UINT *pTag);       // 11
    virtual HRESULT OnGlobalTimeUpdated();                                      // 12
    virtual void Hide();                                                        // 13
    virtual void Unhide();                                                      // 14
    virtual HRESULT CloneVisualTree(CVisual **ppClone);                         // 15
    virtual HRESULT UpdateOpacity();                                            // 16 (CLivePreview calls it)
protected:
    virtual void GetMirrorTransform(D2DMatrix *pMatrix);                        // 17
    virtual HRESULT UpdateOffset();                                             // 18

public:
    HRESULT RenderRecursive();
    void PropagateDirtyChildren();
    void SetDirtyFlags(DWORD flags);

    HRESULT AddChild(CVisual *pChild, bool fConnect);
    HRESULT InsertChildAfter(CVisual *pChild, CVisual *pReference);
    HRESULT InsertChildBefore(CVisual *pChild, CVisual *pReference);
    HRESULT RemoveChild(CVisual *pChild);
    HRESULT RemoveAllChildren();
    HRESULT MoveToFront();
    HRESULT SetIsVisible(bool fVisible);
    // PORT10: not in the original (docs/dcomp-plan.md D5b): the visual and its children clipped to a geometry in its own
    // coordinates (before its transform), at once (dwmcore's VISUAL_SETCLIP). Windows 7's udwm clips through meshes only.
    HRESULT SetClip(CResource *pGeometry);

    HRESULT AddInstruction(CRenderDataInstruction *pInstruction);
    HRESULT ClearInstructions();

    void SetOpacity(double opacity);
    void SetOffset(const POINT *ppt);
    void SetScale(double sx, double sy);
    void SetRTLMirror(bool fMirror);
    void SetInsetFromParent(const MARGINS &inset);
    void SetInsetFromParentLeft(int value);
    void SetInsetFromParentTop(int value);
    void SetInsetFromParentRight(int value);
    void SetInsetFromParentBottom(int value);

    void SetInterpolationMode(UINT mode);
    void ClearInterpolationMode();
    void DisablePrefiltering();
    void DisableTrilinearFiltering();
    void DisableAnisotropicFiltering();
    void DisableZBuffer();

    HRESULT SetColorTransform(const MilColorTransform &transform);
    HRESULT SetColorTransformRoot();
    HRESULT SetRenderForCapture(bool fEnable);
    HRESULT SetHasContextualizedOpacity(bool fEnable);
    HRESULT ApplyContextualizedOpacityParameter(double opacity);

    void MouseEnter();
    void MouseLeave();
    bool TransformFromParent(const POINT &pt, POINT *pptOut);
    void GetLocalToWorldTransform(D2DMatrix *pMatrix);

    CResource *GetVisualResource() const { return m_pVisualRes; }
    MIL_CHANNEL__ *GetChannel() const;
    CVisual *GetParent() const { return m_pParent; }
    const SIZE &GetSize() const { return m_size; }
    const POINT &GetOffset() const { return m_offset; }
    double GetOpacity() const { return m_opacity; }
    DWORD GetDirtyFlags() const { return m_dirtyFlags; }

protected:
    CVisual();
    template <typename T, typename... Args> friend T *HeapNew(Args... args);

    HRESULT UpdateTransform();
    HRESULT UpdateRenderOptions();
    bool GetCurrentTransform(D2DMatrix *pMatrix);

public:
    CResource *m_pVisualRes;                    // +0x10 TYPE_VISUAL
    CVisual *m_pParent;                         // +0x18 set by SetParent, not AddRef'd
    VisualCollection m_children;                // +0x20
    DWORD m_dirtyFlags;                         // +0x50
    BYTE m_stateFlags;                          // +0x54
    CResource *m_pRenderDataRes;                // +0x58 TYPE_RENDERDATA, created on first UpdateRenderData
    CResource *m_pTransformRes;                 // +0x60 TYPE_MATRIXTRANSFORM, created on first UpdateTransform
    POINT m_offset;                             // +0x68
    SIZE m_size;                                // +0x70
    MARGINS m_insetFromParent;                  // +0x78 0x7FFFFFFF = unset
    double m_rotationDeg;                       // +0x88 never written in the binary
    double m_scaleX;                            // +0x90
    double m_scaleY;                            // +0x98
    double m_opacity;                           // +0xA0
    UINT m_hitTestTag;                          // +0xA8 -2 by default, -1 excludes the subtree
    VisualRenderOptions m_renderOptions;        // +0xAC
    DynArray<CRenderDataInstruction *> m_instructions;  // +0xC0
};
static_assert(offsetof(CVisual, m_children) == 0x20, "CVisual layout");
static_assert(offsetof(CVisual, m_dirtyFlags) == 0x50, "CVisual layout");
static_assert(offsetof(CVisual, m_offset) == 0x68, "CVisual layout");
static_assert(offsetof(CVisual, m_insetFromParent) == 0x78, "CVisual layout");
static_assert(offsetof(CVisual, m_opacity) == 0xA0, "CVisual layout");
static_assert(offsetof(CVisual, m_renderOptions) == 0xAC, "CVisual layout");
static_assert(offsetof(CVisual, m_instructions) == 0xC0, "CVisual layout");
static_assert(sizeof(CVisual) == 0xE0, "CVisual layout");
