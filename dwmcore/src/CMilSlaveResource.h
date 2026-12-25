#pragma once

// docs/CMilSlaveResource.md: the base of every server-side resource. A resource keeps the list of the resources that
// depend on it (+0x10, no references), and holds a reference on each resource it depends on (RegisterNotifier).
// NotifyOnChanged walks the dependents; the counter in m_flags bits 1-2 stops it at cycles.

#include "CMILCOMBase.h"
#include "CPtrArrayBase.h"
#include "DynArray.h"
#include "Instrumentation.h"
#include "milcore.h"

class CComposition;
class CMilSlaveHandleTable;

// The flags NotifyOnChanged passes to every OnChanged of the walk (the PDB's NotificationEventArgs::Flags). Only 0 is
// passed by the resources of layer 5; the others come with their senders.
namespace NotificationEventArgs
{
    enum Flags
    {
        None = 0,
    };
}

class CMilNode;

class CMilSlaveResource : public CMILCOMBase
{
public:
    // Vtable 0x7FF4E1768B0.
    DECLARE_MIL_COM_BASE                                                                // +0x00 .. +0x10
    ~CMilSlaveResource() override {}                                                    // +0x18
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;                          // +0x20 E_NOTIMPL
    virtual HRESULT Initialize();                                                       // +0x28 S_OK
    virtual bool IsOfType(MIL_RESOURCE_TYPE type) const = 0;                            // +0x30
    virtual void UnRegisterNotifiers();                                                 // +0x38 nothing
    // OpenDWM (docs/CMilNode.md): the resource's table-driven state, nullptr for one without.
    virtual CMilNode *GetMilNode() { return nullptr; }

protected:
    virtual BOOL OnChanged(NotificationEventArgs::Flags flags);                         // +0x40 TRUE: walk on

public:
    void NotifyOnChanged(NotificationEventArgs::Flags flags);
    HRESULT RegisterNotifier(CMilSlaveResource *pSource);
    void UnRegisterNotifierInternal(CMilSlaveResource *pSource);

    // The walk counter in m_flags bits 1-2 (WPF's EnterResource / LeaveResource, inlined in the binary): Enter
    // increments it (mod 4) and returns whether this is the outermost entry; Leave decrements it.
    bool EnterResource()
    {
        m_flags ^= (m_flags ^ ((m_flags & ~1u) + 2)) & 6;
        return (m_flags & 6) == 2;
    }
    void LeaveResource() { m_flags ^= (m_flags ^ (2 * (m_flags >> 1) - 2)) & 6; }
    bool IsInResourceWalk() const { return ((m_flags >> 1) & 3) != 0; }

    // m_flags bit 0: the cached value of a transform, geometry or brush is out of date (set by their OnChanged).
    bool IsDirty() const { return (m_flags & 1) != 0; }
    void SetDirty() { m_flags |= 1; }
    void ClearDirty() { m_flags &= ~1u; }

protected:
    CMilSlaveResource() : m_flags(0) {}

    HRESULT RegisterNNotifiersInternal(CMilSlaveResource **ppSources, UINT cSources);
    void UnRegisterNNotifiersInternal(CMilSlaveResource **ppSources, UINT cSources);

    // Unregisters from a source held in a field and clears the field (the pattern of every UnRegisterNotifiers).
    template <typename T>
    void UnRegisterNotifier(T *&pSource)
    {
        UnRegisterNotifierInternal(pSource);
        pSource = nullptr;
    }

    // The binary's only instance of the template AddHandleToArrayAndReplace<T>.
    HRESULT AddHandleToArrayAndReplace(UINT *pHandle, MIL_RESOURCE_TYPE type, DynArray<CMilSlaveResource *, 1> *pArray,
                                       CMilSlaveHandleTable *pTable);

public:
    CPtrArray<CMilSlaveResource> m_dependents;  // +0x10 the resources that registered on this one
    DWORD m_flags;                              // +0x18 bit 0 dirty, bits 1-2 the walk counter
};
static_assert(offsetof(CMilSlaveResource, m_dependents) == 0x10, "CMilSlaveResource layout");
static_assert(offsetof(CMilSlaveResource, m_flags) == 0x18, "CMilSlaveResource layout");
static_assert(sizeof(CMilSlaveResource) == 0x20, "CMilSlaveResource layout");

// ---------------------------------------------------------------------------------------------------------------------
// Typed access (Globals.md section 6.1).

// The resource as a T when it is of the type; NULL (S_OK) when there is none, E_INVALIDARG when it is of another type.
// One instance per T in the binary (0x7FF4E0B9E90, 0x7FF4E0BA14C, 0x7FF4E0CBBAC, 0x7FF4E0D3C58, 0x7FF4E0E99EC ...), each
// specialized for its caller's type.
template <typename T>
HRESULT GetTypeSpecificResource(CMilSlaveResource *pResource, MIL_RESOURCE_TYPE type, T **ppOut)
{
    HRESULT hr = S_OK;
    *ppOut = nullptr;
    if (pResource)
    {
        if (pResource->IsOfType(type))
        {
            *ppOut = static_cast<T *>(pResource);
        }
        else
        {
            hr = E_INVALIDARG;
            DoStackCapture(hr, 50);
        }
    }
    return hr;
}

// The value of a TMilSlaveValue resource, or *pDefault when there is none (0x7FF4E0B9E30, 0x7FF4E0BA0F0, 0x7FF4E0D3BF8,
// 0x7FF4E0E9990; the binary's instances ignore `type` and pass their template's type).
template <typename T, typename V>
HRESULT GetCurrentValue(const T *pDefault, CMilSlaveResource *pResource, MIL_RESOURCE_TYPE type, T *pOut)
{
    V *pValue;
    *pOut = *pDefault;
    HRESULT hr = GetTypeSpecificResource<V>(pResource, type, &pValue);
    if (FAILED(hr))
        DoStackCapture(hr, 104);
    else if (pValue)
        *pOut = pValue->m_value;
    return hr;
}

// 0x7FF4E0DF144 UnmarshalResourceArray (Globals.md section 6.2)
// PORT10: type2 is a second type the handles may have (TYPE_NULL: none), as the dispatcher's optType2.
HRESULT UnmarshalResourceArray(const BYTE *&pbData, UINT &cbData, UINT cbArray, MIL_RESOURCE_TYPE type,
                               __int64 unused, UINT &cResources, CMilSlaveResource **&ppResources,
                               CMilSlaveHandleTable *pTable, bool fAllowNull, MIL_RESOURCE_TYPE type2 = TYPE_NULL);

