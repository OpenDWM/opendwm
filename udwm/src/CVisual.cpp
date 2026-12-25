#include "CVisual.h"
#include "CRenderDataInstruction.h"
#include "CResource.h"
#include "D2DMath.h"
#include "Globals.h"

// 0x7FF72FEA420 gMilColorTransfIdentity
const MilColorTransform gMilColorTransfIdentity =
{
    {
        1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f, 1.0f,
    }
};

#pragma pack(push, 4)
struct MILCMD_VISUAL_HANDLE         // 33 SETCONTENT, 35 REMOVECHILD, 29 SETTRANSFORM, 37, 40, 41, 42
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT Value;
};

struct MILCMD_VISUAL_INSERTCHILDAT  // 36
{
    UINT Type;
    HMIL_RESOURCE Handle;
    HMIL_RESOURCE hChild;
    UINT Index;
};

struct MILCMD_VISUAL_SETOFFSET      // 28, OpenDWM's extended form (dwmcore milcore.h): the original sends 24 bytes, no Z
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double X;
    double Y;
    double Z;                       // PORT10: always 0 (docs/dcomp-plan.md §5.4 item 5)
};
static_assert(sizeof(MILCMD_VISUAL_SETOFFSET) == 32, "MILCMD_VISUAL_SETOFFSET");

struct MILCMD_RENDERDATA            // 25, followed by the records
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT cbData;
};

struct MILCMD_VISUAL_SETRENDEROPTIONS  // 32
{
    UINT Type;
    HMIL_RESOURCE Handle;
    VisualRenderOptions Options;
};

struct MILCMD_COLORTRANSFORMRESOURCE   // 24
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilColorTransform Value;
};

struct MILCMD_MATRIXTRANSFORM       // 135
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double M11, M12, M21, M22, Dx, Dy;
    UINT Reserved;
};

struct MILCMD_VISUAL_ADDRENDERPARAMETER   // 38
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT ParameterType;     // 2 = contextualized opacity (guess)
    BYTE Reserved[0x14];
    double Value;           // +0x20
    BYTE Reserved2[8];
};
#pragma pack(pop)
static_assert(sizeof(MILCMD_VISUAL_SETRENDEROPTIONS) == 0x1C, "MILCMD_VISUAL_SETRENDEROPTIONS");
static_assert(sizeof(MILCMD_COLORTRANSFORMRESOURCE) == 0x6C, "MILCMD_COLORTRANSFORMRESOURCE");
static_assert(sizeof(MILCMD_MATRIXTRANSFORM) == 0x3C, "MILCMD_MATRIXTRANSFORM");
static_assert(sizeof(MILCMD_VISUAL_ADDRENDERPARAMETER) == 0x30, "MILCMD_VISUAL_ADDRENDERPARAMETER");

const UINT MilCmdColorTransformResource = 24;
const UINT MilCmdVisualSetOffset = 28;
const UINT MilCmdVisualSetTransform = 29;
const UINT MilCmdVisualSetClip = 30;           // PORT10: SetClip
const UINT MilCmdVisualSetAlpha = 31;
const UINT MilCmdVisualSetRenderOptions = 32;
const UINT MilCmdVisualSetContent = 33;
const UINT MilCmdVisualRemoveAllChildren = 34;
const UINT MilCmdVisualRemoveChild = 35;
const UINT MilCmdVisualInsertChildAt = 36;
const UINT MilCmdVisualSetColorTransform = 37;
const UINT MilCmdVisualAddRenderParameter = 38;
const UINT MilCmdVisualSetContextualizedOpacity = 40;
const UINT MilCmdVisualSetColorTransformRoot = 41;
const UINT MilCmdVisualSetRenderForCapture = 42;
const UINT MilCmdMatrixTransform = 135;

// Relative change test used by SetOpacity/SetScale: |(old - new) / new| >= 1.1920929e-6 in single precision,
// dividing by 1 when the new value is 0.
static bool SignificantlyDifferent(double oldValue, double newValue)
{
    float flNew = (float)newValue;
    float divisor = flNew == 0.0f ? 1.0f : flNew;
    return fabsf(((float)oldValue - flNew) / divisor) >= 1.1920929e-6f;
}

// ---- VisualCollection ------------------------------------------------------------------------------------

// 0x7FF72FB07EC VisualCollection::VisualCollection
// The owner pointer is set by CVisual's constructor.
VisualCollection::VisualCollection()
{
}

// 0x7FF72FBAEEC VisualCollection::~VisualCollection
// Frees the array only; the owner releases the children (CVisual::RemoveAllChildren).
VisualCollection::~VisualCollection()
{
}

// 0x7FF72FDA200 VisualCollection::`scalar deleting destructor' (the free)
void __cdecl VisualCollection::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

static void RemoveAtIndex(DynArray<CVisual *> &children, UINT index)
{
    if (index >= children.GetCount())
    {
        MilTrace(E_INVALIDARG, 0x17D);
        return;
    }
    for (UINT i = index; i + 1 < children.GetCount(); ++i)
        children[i] = children[i + 1];
    --children.m_cCount;
}

// 0x7FF72FA3480 VisualCollection::InsertRelative
// Inserts pChild after (fAfter) or before pReference; with no reference, fAfter puts it at the bottom and
// !fAfter on top. A child already in this list is moved. The index sent with opcode 36 is the local list index,
// which also counts disconnected children (docs/VisualCollection.md, open question 1).
HRESULT VisualCollection::InsertRelative(CVisual *pChild, CVisual *pReference, bool fAfter, bool fConnect)
{
    UINT count = m_children.GetCount();
    UINT iReference = (UINT)-1;
    bool fChildBeforeReference = false;
    for (UINT i = 0; i < count; ++i)
    {
        if (m_children[i] == pChild && iReference == (UINT)-1 && pReference)
            fChildBeforeReference = true;
        if (m_children[i] == pReference)
            iReference = i;
    }

    UINT iChild = (UINT)-1;
    for (UINT i = 0; i < count; ++i)
    {
        if (m_children[i] == pChild)
            iChild = i;
    }

    HRESULT hr = S_OK;
    if (pReference)
    {
        if (iReference == (UINT)-1)
        {
            MilTrace(E_HANDLE, 0x63);
            return E_HANDLE;
        }
    }
    else if (fAfter)
    {
        iReference = (UINT)-1;
        fChildBeforeReference = false;
    }
    else
    {
        iReference = count;
        fChildBeforeReference = true;
    }

    if (pChild->m_pParent == m_pOwner)
    {
        // Already a child: take it out of the list and disconnect it.
        RemoveAtIndex(m_children, iChild);

        MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualRemoveChild, 0, pChild->GetVisualResource()->GetHandle() };
        hr = m_pOwner->GetVisualResource()->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 137);
            return hr;
        }
        if (fChildBeforeReference)
            --iReference;
        pChild->m_stateFlags &= ~VISUAL_STATE_CONNECTED;
    }
    else
    {
        hr = pChild->SetParent(m_pOwner);
        if (FAILED(hr))
        {
            MilTrace(hr, 152);
            return hr;
        }
        pChild->AddRef();
    }

    UINT index = iReference + (fAfter ? 1 : 0);
    if (index > m_children.GetCount())
    {
        MilTrace(E_INVALIDARG, 0x1AC);
    }
    else
    {
        HRESULT hrAdd = m_children.AddMultiple(1, nullptr);
        if (FAILED(hrAdd))
        {
            MilTrace(hrAdd, 0x1B5);
        }
        else
        {
            for (UINT i = m_children.GetCount() - 1; i > index; --i)
                m_children[i] = m_children[i - 1];
            m_children[index] = pChild;
        }
    }

    if (fConnect)
    {
        MILCMD_VISUAL_INSERTCHILDAT cmd = { MilCmdVisualInsertChildAt, 0, pChild->GetVisualResource()->GetHandle(), index };
        hr = m_pOwner->GetVisualResource()->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 176);
            return hr;
        }
        pChild->m_stateFlags |= VISUAL_STATE_CONNECTED;
    }
    return hr;
}

// 0x7FF72FA3A88 VisualCollection::CompNodeReconnectChild
// Reconnects at index 0 (the bottom of dwmcore's list), whatever the local position.
HRESULT VisualCollection::CompNodeReconnectChild(CVisual *pChild)
{
    MILCMD_VISUAL_INSERTCHILDAT cmd = { MilCmdVisualInsertChildAt, 0, pChild->GetVisualResource()->GetHandle(), 0 };
    HRESULT hr = m_pOwner->GetVisualResource()->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x13F);
    return hr;
}

// 0x7FF72FBAF1C VisualCollection::CompNodeDisconnectChild
HRESULT VisualCollection::CompNodeDisconnectChild(CVisual *pChild)
{
    MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualRemoveChild, 0, pChild->GetVisualResource()->GetHandle() };
    HRESULT hr = m_pOwner->GetVisualResource()->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x15D);
    return hr;
}

// 0x7FF72FBAD0C VisualCollection::Remove
HRESULT VisualCollection::Remove(CVisual *pChild)
{
    if (!pChild->m_pParent)
        return S_OK;

    UINT index;
    for (index = 0; index < m_children.GetCount(); ++index)
    {
        if (m_children[index] == pChild)
            break;
    }
    if (index == m_children.GetCount())
        return S_OK;

    HRESULT hr = S_OK;
    if (pChild->m_stateFlags & VISUAL_STATE_CONNECTED)
    {
        MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualRemoveChild, 0, pChild->GetVisualResource()->GetHandle() };
        hr = m_pOwner->GetVisualResource()->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0xE5);
            return hr;
        }
    }

    RemoveAtIndex(m_children, index);

    hr = pChild->SetParent(nullptr);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xEA);
        return hr;
    }
    pChild->Release();
    return hr;
}

// 0x7FF72FBAE1C VisualCollection::RemoveAll
// Detaches and releases every child, then clears the dwmcore node with a single opcode 34.
HRESULT VisualCollection::RemoveAll()
{
    HRESULT hr = S_OK;
    if (m_children.GetCount())
    {
        for (UINT i = 0; i < m_children.GetCount(); ++i)
        {
            hr = m_children[i]->SetParent(nullptr);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x103);
                return hr;
            }
            ReleaseInterface(m_children[i]);
        }

        MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualRemoveAllChildren, 0, 0 };
        hr = m_pOwner->GetVisualResource()->Send(&cmd, 8);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x10B);
            return hr;
        }
    }

    m_children.Reset();
    return hr;
}

// ---- CVisual ---------------------------------------------------------------------------------------------

// 0x7FF72FB075C CVisual::CVisual
CVisual::CVisual()
    : m_scaleX(1.0), m_scaleY(1.0), m_opacity(1.0), m_hitTestTag(HITTEST_UNHANDLED)
{
    m_insetFromParent.cxLeftWidth = 0x7FFFFFFF;
    m_insetFromParent.cyTopHeight = 0x7FFFFFFF;
    m_insetFromParent.cxRightWidth = 0x7FFFFFFF;
    m_insetFromParent.cyBottomHeight = 0x7FFFFFFF;
    m_children.m_pOwner = this;
}

// 0x7FF72FBAE70 CVisual::~CVisual
// Clearing the instructions marks the parent chain dirty; RemoveAllChildren sends opcode 34.
CVisual::~CVisual()
{
    ClearInstructions();
    RemoveAllChildren();
    ReleaseInterface(m_pRenderDataRes);
    ReleaseInterface(m_pVisualRes);
    ReleaseInterface(m_pTransformRes);
}

// 0x7FF72FBBF9C CVisual::Create
HRESULT CVisual::Create(MIL_CHANNEL__ *const pChannel, CVisual **ppVisual)
{
    if (!ppVisual)
    {
        MilTrace(E_INVALIDARG, 0x1E);
        return E_INVALIDARG;
    }

    CVisual *pVisual = HeapNew<CVisual>();
    if (!pVisual)
    {
        MilTrace(E_OUTOFMEMORY, 0x1E);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pVisual->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1E);
        pVisual->Release();
        return hr;
    }

    *ppVisual = pVisual;
    return hr;
}

// 0x7FF72FB0730 CVisual::Initialize
HRESULT CVisual::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CResource::Create(TYPE_VISUAL, pChannel, &m_pVisualRes);
    if (FAILED(hr))
        MilTrace(hr, 0x46);
    return hr;
}

MIL_CHANNEL__ *CVisual::GetChannel() const
{
    return m_pVisualRes->GetChannel();
}

// 0x7FF72FA1120 CVisual::RenderRecursive
// Validates this visual, then its dirty children top-most first, then the post-subgraph step.
HRESULT CVisual::RenderRecursive()
{
    HRESULT hr = S_OK;
    if (m_dirtyFlags & ~VISUAL_DIRTY_DESCENDANT)
    {
        hr = ValidateVisual();
        if (FAILED(hr))
        {
            MilTrace(hr, 468);
            return hr;
        }
    }

    if (m_dirtyFlags & VISUAL_DIRTY_DESCENDANT)
    {
        for (UINT i = m_children.GetCount(); i-- > 0;)
        {
            hr = m_children.GetAt(i)->RenderRecursive();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x1E7);
                return hr;
            }
        }
        m_dirtyFlags &= ~VISUAL_DIRTY_DESCENDANT;
    }

    if (m_dirtyFlags & ~VISUAL_DIRTY_DESCENDANT)
    {
        hr = ValidateVisualPostSubgraph();
        if (FAILED(hr))
            MilTrace(hr, 500);
    }
    return hr;
}

// 0x7FF72FA146C CVisual::PropagateDirtyChildren
void CVisual::PropagateDirtyChildren()
{
    for (CVisual *p = m_pParent; p && !(p->m_dirtyFlags & VISUAL_DIRTY_DESCENDANT); p = p->m_pParent)
        p->m_dirtyFlags |= VISUAL_DIRTY_DESCENDANT;
}

// 0x7FF72FA148C CVisual::SetDirtyFlags
void CVisual::SetDirtyFlags(DWORD flags)
{
    if ((flags & m_dirtyFlags) != flags)
    {
        m_dirtyFlags |= flags;
        PropagateDirtyChildren();
    }
}

// 0x7FF72FA14E0 CVisual::ValidateVisual
// Processes layout, render data, offset, transform, opacity and render options in that order; a failure
// leaves the remaining bits dirty.
HRESULT CVisual::ValidateVisual()
{
    HRESULT hr = S_OK;
    if (m_dirtyFlags & VISUAL_DIRTY_LAYOUT)
    {
        hr = UpdateLayout();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xAF);
            return hr;
        }
        m_dirtyFlags &= ~VISUAL_DIRTY_LAYOUT;
    }
    if (m_dirtyFlags & VISUAL_DIRTY_RENDERDATA)
    {
        hr = UpdateRenderData();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xB6);
            return hr;
        }
        m_dirtyFlags &= ~VISUAL_DIRTY_RENDERDATA;
    }
    if (m_dirtyFlags & VISUAL_DIRTY_OFFSET)
    {
        hr = UpdateOffset();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xBD);
            return hr;
        }
        m_dirtyFlags &= ~VISUAL_DIRTY_OFFSET;
    }
    if (m_dirtyFlags & VISUAL_DIRTY_TRANSFORM)
    {
        hr = UpdateTransform();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xC4);
            return hr;
        }
        m_dirtyFlags &= ~VISUAL_DIRTY_TRANSFORM;
    }
    if (m_dirtyFlags & VISUAL_DIRTY_OPACITY)
    {
        hr = UpdateOpacity();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xCB);
            return hr;
        }
        m_dirtyFlags &= ~VISUAL_DIRTY_OPACITY;
    }
    if (m_dirtyFlags & VISUAL_DIRTY_RENDEROPTIONS)
    {
        hr = UpdateRenderOptions();
        if (FAILED(hr))
            MilTrace(hr, 0xD2);
        else
            m_dirtyFlags &= ~VISUAL_DIRTY_RENDEROPTIONS;
    }
    return hr;
}

// 0x7FF72FAFBA4 CVisual::OnGlobalTimeUpdated (folded with slot 4)
HRESULT CVisual::ValidateVisualPostSubgraph()
{
    return S_OK;
}

// 0x7FF72FAFBA4 CVisual::OnGlobalTimeUpdated
HRESULT CVisual::OnGlobalTimeUpdated()
{
    return S_OK;
}

// 0x7FF72FBC3D0 CVisual::OnMouseLeave (folded with slots 8 and 10)
void CVisual::OnMouseEnter()
{
}

// 0x7FF72FBC3D0 CVisual::OnMouseLeave
void CVisual::OnMouseLeave()
{
}

// 0x7FF72FBC3D0 CVisual::OnMouseLeave (folded)
void CVisual::OnMouseLeftButton(bool fDown)
{
    UNREFERENCED_PARAMETER(fDown);
}

// 0x7FF72FBD19C CVisual::MouseEnter
void CVisual::MouseEnter()
{
    OnMouseEnter();
}

// 0x7FF72FBD18C CVisual::MouseLeave
void CVisual::MouseLeave()
{
    OnMouseLeave();
}

// 0x7FF72FA2C0C CVisual::ClearInstructions
HRESULT CVisual::ClearInstructions()
{
    if ((int)m_instructions.GetCount() > 0)
    {
        for (UINT i = 0; i < m_instructions.GetCount(); ++i)
            ReleaseInterface(m_instructions[i]);
        m_instructions.Reset();
        SetDirtyFlags(VISUAL_DIRTY_RENDERDATA);
    }
    return S_OK;
}

// 0x7FF72FA77DC CVisual::AddInstruction
HRESULT CVisual::AddInstruction(CRenderDataInstruction *pInstruction)
{
    if (!pInstruction)
        return S_OK;

    pInstruction->AddRef();
    HRESULT hr = m_instructions.Add(pInstruction);
    if (FAILED(hr))
        MilTrace(hr, 0x5A);
    else
        SetDirtyFlags(VISUAL_DIRTY_RENDERDATA);
    return hr;
}

// 0x7FF72FA2E70 CVisual::UpdateRenderData
// Serializes the instructions into one opcode 25 stream on the render-data resource, created and bound to the
// visual (opcode 33) on first use. Each instruction with a non-zero size takes size + 4 bytes. The buffer is
// zeroed here (the original sends uninitialized heap bytes in the record pads).
HRESULT CVisual::UpdateRenderData()
{
    HRESULT hr;
    if (!m_pRenderDataRes)
    {
        hr = CResource::Create(TYPE_RENDERDATA, m_pVisualRes->GetChannel(), &m_pRenderDataRes);
        if (FAILED(hr))
        {
            MilTrace(hr, 365);
            return hr;
        }

        MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualSetContent, 0, m_pRenderDataRes->GetHandle() };
        hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 372);
            return hr;
        }
    }

    UINT cbTotal = 0;
    BYTE *pBuffer = nullptr;
    UINT count = (int)m_instructions.GetCount() > 0 ? m_instructions.GetCount() : 0;
    for (UINT i = 0; i < count; ++i)
    {
        int cb = 0;
        hr = m_instructions[i]->GetInstructionSize(&cb);
        if (FAILED(hr))
        {
            MilTrace(hr, 394);
            return hr;
        }
        if (cb > 0)
        {
            UINT cbNext = cbTotal + 4;
            if (cbNext < 4)
            {
                MilTrace(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 398);
                return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            }
            cbTotal = cbNext + cb;
            if (cbTotal < (UINT)cb)
            {
                MilTrace(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 399);
                return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            }
        }
    }

    if (cbTotal)
    {
        pBuffer = (BYTE *)WPF::g_pProcessHeap->AllocClear(cbTotal);
        if (!pBuffer)
        {
            MilTrace(E_OUTOFMEMORY, 0x198);
            return E_OUTOFMEMORY;
        }

        BYTE *pWrite = pBuffer;
        for (UINT i = 0; i < count; ++i)
        {
            int cb = 0;
            hr = m_instructions[i]->GetInstructionSize(&cb);
            if (FAILED(hr))
            {
                MilTrace(hr, 416);
                goto Cleanup;
            }
            if (cb > 0)
            {
                hr = m_instructions[i]->WriteInstruction(pWrite, this);
                if (FAILED(hr))
                {
                    MilTrace(hr, 420);
                    goto Cleanup;
                }
                pWrite += cb + 4;
            }
        }
    }

    {
        MILCMD_RENDERDATA cmd = { MilCmdRenderData, 0, cbTotal };
        hr = m_pRenderDataRes->SendWithData(&cmd, sizeof(cmd), pBuffer, cbTotal);
        if (FAILED(hr))
            MilTrace(hr, 442);
    }

Cleanup:
    if (pBuffer)
        WPF::g_pProcessHeap->Free(pBuffer);
    return hr;
}

// 0x7FF72FA31CC CVisual::SetOpacity
void CVisual::SetOpacity(double opacity)
{
    if (SignificantlyDifferent(m_opacity, opacity))
    {
        m_opacity = opacity;
        SetDirtyFlags(VISUAL_DIRTY_OPACITY);
    }
}

// 0x7FF72FA329C CVisual::SetIsVisible
// Connects or disconnects this visual from its parent's dwmcore node (the visual must have a parent).
HRESULT CVisual::SetIsVisible(bool fVisible)
{
    if (((m_stateFlags & VISUAL_STATE_CONNECTED) != 0) == fVisible)
        return S_OK;

    m_stateFlags = (BYTE)((m_stateFlags & ~VISUAL_STATE_CONNECTED) | (fVisible ? VISUAL_STATE_CONNECTED : 0));
    HRESULT hr;
    if (fVisible)
    {
        hr = m_pParent->m_children.CompNodeReconnectChild(this);
        if (FAILED(hr))
            MilTrace(hr, 0x59C);
    }
    else
    {
        hr = m_pParent->m_children.CompNodeDisconnectChild(this);
        if (FAILED(hr))
            MilTrace(hr, 0x5A0);
    }
    return hr;
}

// PORT10: not in the original (CVisual.h). dwmcore's VISUAL_SETCLIP (opcode 30, a handle like SETTRANSFORM's), whose clip
// dwmcore applies under the visual's own transform (CDrawingContext::PreSubgraph: the transform, then the effects).
HRESULT CVisual::SetClip(CResource *pGeometry)
{
    MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualSetClip, 0, pGeometry ? pGeometry->GetHandle() : 0 };
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 40010);
    return hr;
}

// 0x7FF72FA32D8 CVisual::SetParent
HRESULT CVisual::SetParent(CVisual *pParent)
{
    m_pParent = pParent;
    if (!pParent)
        m_stateFlags &= ~VISUAL_STATE_CONNECTED;
    if (m_dirtyFlags)
        PropagateDirtyChildren();
    return S_OK;
}

// 0x7FF72FA39CC CVisual::SetOffset
void CVisual::SetOffset(const POINT *ppt)
{
    if (ppt->x != m_offset.x || ppt->y != m_offset.y)
    {
        m_offset = *ppt;
        SetDirtyFlags(VISUAL_DIRTY_OFFSET);
    }
}

// 0x7FF72FA47A8 CVisual::SetSize
HRESULT CVisual::SetSize(const SIZE *pSize)
{
    if (m_size.cx != pSize->cx || m_size.cy != pSize->cy)
    {
        m_size = *pSize;
        if (m_stateFlags & VISUAL_STATE_RTLMIRRORED)
            SetDirtyFlags(VISUAL_DIRTY_TRANSFORM);   // the mirror transform depends on the width
        SetDirtyFlags(VISUAL_DIRTY_LAYOUT);
    }
    return S_OK;
}

// 0x7FF72FA483C CVisual::DoCanvasLayout
// Canvas layout of a child inside sizeParent: per axis, a set near inset positions it, a set far inset
// anchors it to the far edge, both stretch it. Returns false when no inset is set.
bool CVisual::DoCanvasLayout(const SIZE &sizeParent, const MARGINS &inset, const SIZE &sizeChild, POINT *pptOffset,
                             SIZE *pSize)
{
    const int unset = 0x7FFFFFFF;
    if (inset.cxLeftWidth == unset && inset.cxRightWidth == unset && inset.cyTopHeight == unset
        && inset.cyBottomHeight == unset)
        return false;

    POINT pt;
    int width, height;
    if (inset.cxRightWidth == unset)
    {
        pt.x = inset.cxLeftWidth != unset ? inset.cxLeftWidth : 0;
        width = sizeChild.cx;
    }
    else if (inset.cxLeftWidth != unset)
    {
        pt.x = inset.cxLeftWidth;
        width = sizeParent.cx - inset.cxRightWidth - inset.cxLeftWidth;
    }
    else
    {
        pt.x = sizeParent.cx - sizeChild.cx - inset.cxRightWidth;
        width = sizeChild.cx;
    }

    if (inset.cyBottomHeight == unset)
    {
        pt.y = inset.cyTopHeight != unset ? inset.cyTopHeight : 0;
        height = sizeChild.cy;
    }
    else if (inset.cyTopHeight != unset)
    {
        pt.y = inset.cyTopHeight;
        height = sizeParent.cy - inset.cyTopHeight - inset.cyBottomHeight;
    }
    else
    {
        pt.y = sizeParent.cy - sizeChild.cy - inset.cyBottomHeight;
        height = sizeChild.cy;
    }

    pSize->cx = width > 0 ? width : 0;
    pSize->cy = height > 0 ? height : 0;
    *pptOffset = pt;
    return true;
}

// 0x7FF72FA4904 CVisual::SetRTLMirror
void CVisual::SetRTLMirror(bool fMirror)
{
    if (fMirror != ((m_stateFlags & VISUAL_STATE_RTLMIRRORED) != 0))
    {
        m_stateFlags ^= VISUAL_STATE_RTLMIRRORED;
        SetDirtyFlags(VISUAL_DIRTY_TRANSFORM);
    }
}

// 0x7FF72FA54F0 CVisual::SetInsetFromParentLeft
void CVisual::SetInsetFromParentLeft(int value)
{
    if (m_insetFromParent.cxLeftWidth != value)
    {
        m_insetFromParent.cxLeftWidth = value;
        SetDirtyFlags(VISUAL_DIRTY_LAYOUT);
    }
}

// 0x7FF72FA5508 CVisual::SetInsetFromParentTop
void CVisual::SetInsetFromParentTop(int value)
{
    if (m_insetFromParent.cyTopHeight != value)
    {
        m_insetFromParent.cyTopHeight = value;
        SetDirtyFlags(VISUAL_DIRTY_LAYOUT);
    }
}

// 0x7FF72FA5524 CVisual::SetInsetFromParentBottom
void CVisual::SetInsetFromParentBottom(int value)
{
    if (m_insetFromParent.cyBottomHeight != value)
    {
        m_insetFromParent.cyBottomHeight = value;
        SetDirtyFlags(VISUAL_DIRTY_LAYOUT);
    }
}

// 0x7FF72FA5EF0 CVisual::SetInsetFromParentRight
void CVisual::SetInsetFromParentRight(int value)
{
    if (m_insetFromParent.cxRightWidth != value)
    {
        m_insetFromParent.cxRightWidth = value;
        SetDirtyFlags(VISUAL_DIRTY_LAYOUT);
    }
}

// 0x7FF72FB13EC CVisual::SetInsetFromParent
void CVisual::SetInsetFromParent(const MARGINS &inset)
{
    if (m_insetFromParent.cyTopHeight != inset.cyTopHeight || m_insetFromParent.cxLeftWidth != inset.cxLeftWidth
        || m_insetFromParent.cxRightWidth != inset.cxRightWidth
        || m_insetFromParent.cyBottomHeight != inset.cyBottomHeight)
    {
        m_insetFromParent = inset;
        SetDirtyFlags(VISUAL_DIRTY_LAYOUT);
    }
}

// 0x7FF72FAFB24 CVisual::UpdateLayout
// Canvas layout inside the parent, then the render data is rebuilt.
HRESULT CVisual::UpdateLayout()
{
    HRESULT hr = S_OK;
    POINT pt;
    SIZE size;
    if (m_pParent && DoCanvasLayout(m_pParent->m_size, m_insetFromParent, m_size, &pt, &size))
    {
        hr = SetSize(&size);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x14D);
            return hr;
        }
        SetOffset(&pt);
    }
    SetDirtyFlags(VISUAL_DIRTY_RENDERDATA);
    return hr;
}

// 0x7FF72FAFCD4 CVisual::UpdateOffset
HRESULT CVisual::UpdateOffset()
{
    MILCMD_VISUAL_SETOFFSET cmd = { MilCmdVisualSetOffset, 0, (double)m_offset.x, (double)m_offset.y, 0.0 };
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x409);
    return hr;
}

// 0x7FF72FB0054 CVisual::SetInterpolationMode
void CVisual::SetInterpolationMode(UINT mode)
{
    if (!(m_renderOptions.flags & RENDEROPTIONS_INTERPOLATIONMODE) || m_renderOptions.interpolationMode != mode)
    {
        m_renderOptions.flags |= RENDEROPTIONS_INTERPOLATIONMODE;
        m_renderOptions.interpolationMode = mode;
        SetDirtyFlags(VISUAL_DIRTY_RENDEROPTIONS);
    }
}

// 0x7FF72FB9760 CVisual::ClearInterpolationMode
void CVisual::ClearInterpolationMode()
{
    if (m_renderOptions.flags & RENDEROPTIONS_INTERPOLATIONMODE)
    {
        m_renderOptions.flags &= ~RENDEROPTIONS_INTERPOLATIONMODE;
        SetDirtyFlags(VISUAL_DIRTY_RENDEROPTIONS);
    }
}

// 0x7FF72FB057C CVisual::SetScale
void CVisual::SetScale(double sx, double sy)
{
    if (SignificantlyDifferent(m_scaleX, sx) || SignificantlyDifferent(m_scaleY, sy))
    {
        m_scaleX = sx;
        m_scaleY = sy;
        SetDirtyFlags(VISUAL_DIRTY_TRANSFORM);
    }
}

// 0x7FF72FB0650 CVisual::UpdateRenderOptions
HRESULT CVisual::UpdateRenderOptions()
{
    MILCMD_VISUAL_SETRENDEROPTIONS cmd = {};
    cmd.Type = MilCmdVisualSetRenderOptions;
    cmd.Options = m_renderOptions;
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x556);
    return hr;
}

// 0x7FF72FB10B0 CVisual::DisablePrefiltering
void CVisual::DisablePrefiltering()
{
    if (!(m_renderOptions.flags & RENDEROPTIONS_NOPREFILTER))
    {
        m_renderOptions.flags |= RENDEROPTIONS_NOPREFILTER;
        m_renderOptions.prefilterOverride = 1;
        SetDirtyFlags(VISUAL_DIRTY_RENDEROPTIONS);
    }
}

// 0x7FF72FB10E4 CVisual::DisableTrilinearFiltering
void CVisual::DisableTrilinearFiltering()
{
    if (!(m_renderOptions.flags & RENDEROPTIONS_NOTRILINEAR))
    {
        m_renderOptions.flags |= RENDEROPTIONS_NOTRILINEAR;
        SetDirtyFlags(VISUAL_DIRTY_RENDEROPTIONS);
    }
}

// 0x7FF72FB1110 CVisual::DisableAnisotropicFiltering
void CVisual::DisableAnisotropicFiltering()
{
    if (!(m_renderOptions.flags & RENDEROPTIONS_NOANISOTROPIC))
    {
        m_renderOptions.flags |= RENDEROPTIONS_NOANISOTROPIC;
        SetDirtyFlags(VISUAL_DIRTY_RENDEROPTIONS);
    }
}

// 0x7FF72FB8A90 CVisual::DisableZBuffer
void CVisual::DisableZBuffer()
{
    if (!(m_renderOptions.flags & RENDEROPTIONS_NOZBUFFER))
    {
        m_renderOptions.flags |= RENDEROPTIONS_NOZBUFFER;
        SetDirtyFlags(VISUAL_DIRTY_RENDEROPTIONS);
    }
}

// 0x7FF72FB070C CVisual::AddChild
// On top of the existing children.
HRESULT CVisual::AddChild(CVisual *pChild, bool fConnect)
{
    return m_children.InsertRelative(pChild, nullptr, false, fConnect);
}

// 0x7FF72FB0858 CVisual::InsertChildAfter
HRESULT CVisual::InsertChildAfter(CVisual *pChild, CVisual *pReference)
{
    return m_children.InsertRelative(pChild, pReference, true, true);
}

// 0x7FF72FC10DC CVisual::InsertChildBefore
HRESULT CVisual::InsertChildBefore(CVisual *pChild, CVisual *pReference)
{
    return m_children.InsertRelative(pChild, pReference, false, true);
}

// 0x7FF72FBAD00 CVisual::RemoveChild
HRESULT CVisual::RemoveChild(CVisual *pChild)
{
    return m_children.Remove(pChild);
}

// 0x7FF72FBAE10 CVisual::RemoveAllChildren
HRESULT CVisual::RemoveAllChildren()
{
    return m_children.RemoveAll();
}

// 0x7FF72FB6BA0 CVisual::SetColorTransformRoot
HRESULT CVisual::SetColorTransformRoot()
{
    MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualSetColorTransformRoot, 0, 1 };
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x31F);
    return hr;
}

// 0x7FF72FBC580 CVisual::UpdateOpacity
HRESULT CVisual::UpdateOpacity()
{
    MILCMD_DOUBLERESOURCE cmd = { MilCmdVisualSetAlpha, 0, m_opacity };
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x4D3);
    return hr;
}

// 0x7FF72FD9FF4 CVisual::Hide
// Sends opacity 0 without changing m_opacity.
void CVisual::Hide()
{
    MILCMD_DOUBLERESOURCE cmd = { MilCmdVisualSetAlpha, 0, 0.0 };
    m_pVisualRes->Send(&cmd, sizeof(cmd));
}

// 0x7FF72FDA038 CVisual::Unhide
void CVisual::Unhide()
{
    UpdateOpacity();
}

// 0x7FF72FBCD90 CVisual::DoHitTest
// Children top-most first; then this visual's bounds. Only roots, or connected visuals whose tag isn't -1,
// take part.
bool CVisual::DoHitTest(const POINT &pt, CVisual **ppHit, UINT *pTag)
{
    CVisual *pHit = nullptr;
    UINT tag = 0;

    if (!m_pParent || ((m_stateFlags & VISUAL_STATE_CONNECTED) && m_hitTestTag != (UINT)-1))
    {
        for (UINT i = m_children.GetCount(); i-- > 0;)
        {
            CVisual *pChild = m_children.GetAt(i);
            POINT ptChild;
            if (pChild->TransformFromParent(pt, &ptChild) && pChild->DoHitTest(ptChild, &pHit, &tag))
                break;
        }

        if (!pHit && pt.x >= 0 && pt.x < m_size.cx && pt.y >= 0 && pt.y < m_size.cy)
        {
            tag = m_hitTestTag;
            pHit = this;
        }
    }

    *ppHit = pHit;
    *pTag = tag;
    return pHit != nullptr;
}

// 0x7FF72FBD070 CVisual::TransformFromParent
bool CVisual::TransformFromParent(const POINT &pt, POINT *pptOut)
{
    pptOut->x = pt.x - m_offset.x;
    pptOut->y = pt.y - m_offset.y;
    if (m_stateFlags & VISUAL_STATE_HASTRANSFORM)
    {
        D2DMatrix m;
        GetCurrentTransform(&m);
        if (!D2DMatrixInverse(&m, nullptr, &m))
            return false;

        D2DVector2 v = { (float)pptOut->x, (float)pptOut->y };
        D3DXVec2TransformCoord(&v, &v, &m);
        pptOut->x = (int)v.x;
        pptOut->y = (int)v.y;
    }
    return true;
}

// 0x7FF72FBD680 CVisual::GetLocalToWorldTransform
// Accumulates the transforms and offsets up to, but not including, the root.
void CVisual::GetLocalToWorldTransform(D2DMatrix *pMatrix)
{
    D2DMatrixIdentity(pMatrix);
    CVisual *pVisual = this;
    do
    {
        D2DMatrix m;
        if (pVisual->GetCurrentTransform(&m))
            D2DMatrixMultiply(pMatrix, pMatrix, &m);
        D2DMatrixTranslation(&m, (float)pVisual->m_offset.x, (float)pVisual->m_offset.y, 0.0f);
        D2DMatrixMultiply(pMatrix, pMatrix, &m);
        pVisual = pVisual->m_pParent;
    } while (pVisual && pVisual->m_pParent);
}

// 0x7FF72FBD704 CVisual::GetCurrentTransform
// Mirror * Scale * Rotation (row vectors); returns whether any part is not the identity.
bool CVisual::GetCurrentTransform(D2DMatrix *pMatrix)
{
    bool fTransform = false;
    D2DMatrix scale, mirror, rotation;
    D2DMatrixIdentity(&scale);
    rotation = scale;
    mirror = scale;

    if (fabsf((float)m_rotationDeg) >= 1.1920929e-6f)
    {
        D2DMatrixRotationZ(&rotation, (float)(m_rotationDeg * 0.01745329238474369));
        fTransform = true;
    }

    if (fabsf((float)m_scaleX - 1.0f) >= 1.1920929e-6f || fabsf((float)m_scaleY - 1.0f) >= 1.1920929e-6f)
    {
        D2DMatrixScaling(&scale, (float)m_scaleX, (float)m_scaleY, 1.0f);
        fTransform = true;
    }

    if (m_stateFlags & VISUAL_STATE_RTLMIRRORED)
    {
        GetMirrorTransform(&mirror);
        fTransform = true;
    }

    D2DMatrixMultiply(pMatrix, &mirror, &scale);
    D2DMatrixMultiply(pMatrix, pMatrix, &rotation);
    return fTransform;
}

// 0x7FF72FDA1C4 CVisual::GetMirrorTransform
// Mirrors about the visual's width (before scaling).
void CVisual::GetMirrorTransform(D2DMatrix *pMatrix)
{
    D2DMatrixIdentity(pMatrix);
    pMatrix->m[0] = -1.0f;
    pMatrix->m[12] = (float)((double)m_size.cx / m_scaleX);
}

// 0x7FF72FDA048 CVisual::UpdateTransform
// Binds a matrix transform resource on first use (opcode 29), then sends the current 2D affine (opcode 135).
HRESULT CVisual::UpdateTransform()
{
    HRESULT hr;
    if (!m_pTransformRes)
    {
        hr = CResource::Create(TYPE_MATRIXTRANSFORM, m_pVisualRes->GetChannel(), &m_pTransformRes);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x420);
            return hr;
        }

        MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualSetTransform, 0, m_pTransformRes->GetHandle() };
        hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x425);
            return hr;
        }
    }

    D2DMatrix m;
    bool fTransform = GetCurrentTransform(&m);
    m_stateFlags = (BYTE)((m_stateFlags & ~VISUAL_STATE_HASTRANSFORM) | (fTransform ? VISUAL_STATE_HASTRANSFORM : 0));

    MILCMD_MATRIXTRANSFORM cmd = {};
    cmd.Type = MilCmdMatrixTransform;
    cmd.M11 = m.m[0];
    cmd.M12 = m.m[1];
    cmd.M21 = m.m[4];
    cmd.M22 = m.m[5];
    cmd.Dx = m.m[12];
    cmd.Dy = m.m[13];
    hr = m_pTransformRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x436);
    return hr;
}

// 0x7FF72FBDB24 CVisual::MoveToFront
HRESULT CVisual::MoveToFront()
{
    CVisual *pParent = m_pParent;
    HRESULT hr = S_OK;
    if (pParent)
    {
        UINT count = pParent->m_children.GetCount();
        if (count && pParent->m_children.GetAt(count - 1) != this)
        {
            AddRef();
            hr = pParent->RemoveChild(this);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x275);
            }
            else
            {
                hr = pParent->AddChild(this, true);
                if (FAILED(hr))
                    MilTrace(hr, 0x278);
            }
            Release();
        }
    }
    return hr;
}

// 0x7FF72FBEDF0 CVisual::CloneVisualTree
// Fills *ppClone (created here when NULL) with clones of the children not marked VISUAL_STATE_NOCLONE and copies
// the visual's properties; the instructions are shared. Subclasses create their own type first.
HRESULT CVisual::CloneVisualTree(CVisual **ppClone)
{
    CVisual *pClone = *ppClone;
    CVisual *pChildClone = nullptr;
    HRESULT hr = S_OK;

    if (!pClone)
    {
        hr = Create(m_pVisualRes->GetChannel(), &pClone);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x62A);
            goto Cleanup;
        }
    }

    for (UINT i = 0; i < m_children.GetCount(); ++i)
    {
        CVisual *pChild = m_children.GetAt(i);
        if (pChild->m_stateFlags & VISUAL_STATE_NOCLONE)
            continue;

        pChild->CloneVisualTree(&pChildClone);     // the result is not checked in the original
        hr = pClone->AddChild(pChildClone, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x63F);
            goto Cleanup;
        }
        ReleaseInterface(pChildClone);
    }

    pClone->SetOffset(&m_offset);
    pClone->SetSize(&m_size);
    pClone->SetScale(m_scaleX, m_scaleY);
    pClone->SetRTLMirror((m_stateFlags & VISUAL_STATE_RTLMIRRORED) != 0);
    if (m_renderOptions.flags)
    {
        pClone->m_renderOptions = m_renderOptions;
        pClone->SetDirtyFlags(VISUAL_DIRTY_RENDEROPTIONS);
    }
    pClone->SetOpacity(m_opacity);
    for (UINT i = 0; i < m_instructions.GetCount(); ++i)
        pClone->AddInstruction(m_instructions[i]);

    *ppClone = pClone;
    pClone = nullptr;

Cleanup:
    if (pClone)
        pClone->Release();
    ReleaseInterface(pChildClone);
    return hr;
}

// 0x7FF72FC3D58 CVisual::SetRenderForCapture
HRESULT CVisual::SetRenderForCapture(bool fEnable)
{
    MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualSetRenderForCapture, 0, (UINT)fEnable };
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x29A);
    return hr;
}

// 0x7FF72FC3DA4 CVisual::SetHasContextualizedOpacity
HRESULT CVisual::SetHasContextualizedOpacity(bool fEnable)
{
    MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualSetContextualizedOpacity, 0, (UINT)fEnable };
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x2D0);
    return hr;
}

// 0x7FF72FC3F74 CVisual::ApplyContextualizedOpacityParameter
HRESULT CVisual::ApplyContextualizedOpacityParameter(double opacity)
{
    MILCMD_VISUAL_ADDRENDERPARAMETER cmd = {};
    cmd.Type = MilCmdVisualAddRenderParameter;
    cmd.ParameterType = 2;
    cmd.Value = opacity;
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x2B5);
    return hr;
}

// 0x7FF72FD9EA0 CVisual::SetColorTransform
// The identity is sent as handle 0; anything else goes into a new colour-transform resource that dwmcore keeps
// alive through the visual.
HRESULT CVisual::SetColorTransform(const MilColorTransform &transform)
{
    CResource *pTransform = nullptr;
    HRESULT hr;

    if (memcmp(&gMilColorTransfIdentity, &transform, sizeof(transform)) != 0)
    {
        hr = CResource::Create(TYPE_COLORTRANSFORMRESOURCE, m_pVisualRes->GetChannel(), &pTransform);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x2F1);
            goto Cleanup;
        }

        MILCMD_COLORTRANSFORMRESOURCE cmd = {};
        cmd.Type = MilCmdColorTransformResource;
        cmd.Value = transform;
        hr = pTransform->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x2F7);
            goto Cleanup;
        }
    }

    {
        MILCMD_VISUAL_HANDLE cmd = { MilCmdVisualSetColorTransform, 0, GetHandle(pTransform) };
        hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x302);
    }

Cleanup:
    ReleaseInterface(pTransform);
    return hr;
}
