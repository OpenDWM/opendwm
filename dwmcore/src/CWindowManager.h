#pragma once

// docs/CWindowManager.md: the windows of one session: the association of window nodes with window render targets (a
// window's target may be created before or after its node), the table from sprite handles to nodes, the desktop target,
// and the hosting node of a remote session.

#include "CGenericTableMap.h"
#include "CMILRefCountBase.h"
#include "CPtrArrayBase.h"
#include "DynArray.h"

class CPartitionManager;
class CComposition;
class CMilHwndBitmapDuce;
class CMilSlaveHandleTable;
class CSlaveHWndRenderTarget;
class CWindowNode;
class CWindowRenderTarget;

// A window's node and targets (24 bytes), the last target is the connected one.
class CMILWindowAssociationMapEntry
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    UINT64 m_key;                               // +0x00 the window
    CWindowNode *m_pNode;                       // +0x08
    CPtrArray<CWindowRenderTarget> m_targets;   // +0x10

    CWindowRenderTarget *GetLastTarget() const
    {
        SIZE_T cTargets = m_targets.GetCount();
        return cTargets ? m_targets[cTargets - 1] : nullptr;
    }
};
static_assert(sizeof(CMILWindowAssociationMapEntry) == 24, "CMILWindowAssociationMapEntry layout");

class CWindowManager : public CMILRefCountBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    struct SPRITEENTRY
    {
        UINT64 hSprite;
        CWindowNode *pNode;
    };

    static HRESULT Create(CPartitionManager *pPartitionManager, CWindowManager **ppWindowManager);

    CWindowManager();
    ~CWindowManager() override;

    void SetDesktopTarget(CSlaveHWndRenderTarget *pTarget);
    CSlaveHWndRenderTarget *GetDesktopTargetNoAddRef() const { return m_pDesktopTarget; }
    HRESULT FindHostedWindowManager(CWindowManager **ppWindowManager);
    HRESULT UpdateDependentPartitions(CComposition *pComposition);
    HRESULT DirtySprite(CComposition *pComposition, CMilSlaveHandleTable *pTable, UINT64 hSprite, UINT64 param);

    HRESULT UpdateSpriteNode(CComposition *pComposition, UINT64 hSprite, CWindowNode *pNode);
    HRESULT AddWindowNode(CWindowNode *pNode);
    HRESULT RemoveWindowNode(CWindowNode *pNode);
    HRESULT AddWindowTarget(CWindowRenderTarget *pTarget);
    HRESULT RemoveWindowTarget(CWindowRenderTarget *pTarget);
    void SetRootWindowTarget(CWindowRenderTarget *pTarget);
    void SetHostingWindowNode(CWindowNode *pNode);
    // PORT10: OpenDWM's hwnd bitmaps (10240's AddHwndBitmap 0x1800E8E7C, RemoveHwndBitmap 0x1800E908C): each shows the
    // node of its window, kept current by AddWindowNode and RemoveWindowNode.
    HRESULT AddHwndBitmap(CMilHwndBitmapDuce *pBitmap);
    void RemoveHwndBitmap(CMilHwndBitmapDuce *pBitmap);

private:
    HRESULT AddEntry(CMILWindowAssociationMapEntry *pEntry);
    HRESULT FindEntry(UINT64 key, CMILWindowAssociationMapEntry **ppEntry);
    HRESULT RemoveEntry(UINT64 key);
    HRESULT CreateSpriteEntry(UINT64 hSprite, CWindowNode *pNode);
    HRESULT MakeConnection(CWindowNode *pNode, CWindowRenderTarget *pTarget);
    HRESULT BreakConnection(CWindowNode *pNode, CWindowRenderTarget *pTarget);
    HRESULT ShowInHwndBitmaps(CWindowNode *pNode);

public:
    DynArray<CMILWindowAssociationMapEntry *, 0> m_entries;     // +0x10
    DynArray<CWindowRenderTarget *, 0> m_windowTargets;         // +0x30 the connected targets
    CPartitionManager *m_pPartitionManager;                     // +0x50
    RTL_GENERIC_TABLE m_spriteTable;                            // +0x58 SPRITEENTRY
    CSlaveHWndRenderTarget *m_pDesktopTarget;                   // +0xA0 a reference
    CWindowRenderTarget *m_pRootWindowTarget;                   // +0xA8 a reference
    CWindowNode *m_pHostingNode;                                // +0xB0 a reference
    DynArray<CMilHwndBitmapDuce *, 0> m_hwndBitmaps;            // +0xB8 PORT10: no references (AddHwndBitmap)
};
static_assert(offsetof(CWindowManager, m_windowTargets) == 0x30, "CWindowManager layout");
static_assert(offsetof(CWindowManager, m_spriteTable) == 0x58, "CWindowManager layout");
static_assert(offsetof(CWindowManager, m_pDesktopTarget) == 0xA0, "CWindowManager layout");
static_assert(offsetof(CWindowManager, m_hwndBitmaps) == 0xB8, "CWindowManager layout");
