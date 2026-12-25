// docs/CMilSlaveResource.md

#include "CMilSlaveResource.h"
#include "CMilSlaveHandleTable.h"
#include "TMilSlaveValue.h"

// 0x7FF4E0B5748 CMilSlaveResource::QueryInterface (CMILCOMBase::InternalQueryInterface, in the header)
// 0x7FF4E0B10A8 CMilSlaveResource::AddRef (CMILCOMBase::InternalAddRef, in the header)
// 0x7FF4E0B2C70 CMilSlaveResource::Release (CMILCOMBase::InternalRelease, in the header)
// 0x7FF4E0DAE98 CMilSlaveResource::~CMilSlaveResource (in the header; m_dependents' destructor clears the list without
// telling the dependents)

// 0x7FF4E155628 CMilSlaveResource::HrFindInterface (the folded `return E_NOTIMPL`)
HRESULT CMilSlaveResource::HrFindInterface(REFIID riid, void **ppv)
{
    UNREFERENCED_PARAMETER(riid);
    UNREFERENCED_PARAMETER(ppv);
    return E_NOTIMPL;
}

// 0x7FF4E0B44A8 CMilSlaveResource::Initialize (the folded `return S_OK`)
HRESULT CMilSlaveResource::Initialize()
{
    return S_OK;
}

// 0x7FF4E0B44CC CMilSlaveResource::UnRegisterNotifiers (the folded no-op)
void CMilSlaveResource::UnRegisterNotifiers()
{
}

// 0x7FF4E0B44B4 CMilSlaveResource::OnChanged
BOOL CMilSlaveResource::OnChanged(NotificationEventArgs::Flags flags)
{
    UNREFERENCED_PARAMETER(flags);
    return TRUE;
}

// 0x7FF4E0B566C CMilSlaveResource::NotifyOnChanged
// OnChanged on this resource and, when it returns TRUE, NotifyOnChanged on every dependent. A resource already in the
// walk (a cycle) is skipped.
void CMilSlaveResource::NotifyOnChanged(NotificationEventArgs::Flags flags)
{
    if (EnterResource())
    {
        if (OnChanged(flags))
        {
            SIZE_T cDependents = static_cast<UINT>(m_dependents.GetCount());
            for (SIZE_T i = 0; i < cDependents; i++)
                m_dependents[i]->NotifyOnChanged(flags);
        }
    }
    LeaveResource();
}

// 0x7FF4E0DBDCC CMilSlaveResource::RegisterNotifier
// This resource becomes a dependent of pSource, and holds a reference on it. NULL is ignored.
HRESULT CMilSlaveResource::RegisterNotifier(CMilSlaveResource *pSource)
{
    HRESULT hr = S_OK;
    if (pSource)
    {
        hr = pSource->m_dependents.Add(this);
        if (FAILED(hr))
            DoStackCapture(hr, 39);
        else
            pSource->AddRef();
    }
    return hr;
}

// 0x7FF4E0D9CB4 CMilSlaveResource::UnRegisterNotifierInternal
// The inverse of RegisterNotifier: the reference is dropped only when this resource was in the list.
void CMilSlaveResource::UnRegisterNotifierInternal(CMilSlaveResource *pSource)
{
    if (pSource && pSource->m_dependents.Remove(this))
        pSource->Release();
}

// 0x7FF4E0DF0CC CMilSlaveResource::RegisterNNotifiersInternal
// On a failure the sources registered so far are unregistered and cleared in the array.
HRESULT CMilSlaveResource::RegisterNNotifiersInternal(CMilSlaveResource **ppSources, UINT cSources)
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < cSources; i++)
    {
        hr = RegisterNotifier(ppSources[i]);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 138);
            UnRegisterNNotifiersInternal(ppSources, i);
            break;
        }
    }
    return hr;
}

// 0x7FF4E0DE9E4 CMilSlaveResource::UnRegisterNNotifiersInternal
void CMilSlaveResource::UnRegisterNNotifiersInternal(CMilSlaveResource **ppSources, UINT cSources)
{
    for (UINT i = 0; i < cSources; i++)
    {
        UnRegisterNotifierInternal(ppSources[i]);
        ppSources[i] = nullptr;
    }
}

// 0x7FF4E0DEB08 CMilSlaveResource::AddHandleToArrayAndReplace<CMilSlaveResource>
// The handle at *pHandle (in a command payload) becomes the index of its resource in pArray, and this resource registers
// on it. Handle 0 stays 0. A handle that is not of the type fails with E_HANDLE.
HRESULT CMilSlaveResource::AddHandleToArrayAndReplace(UINT *pHandle, MIL_RESOURCE_TYPE type,
                                                      DynArray<CMilSlaveResource *, 1> *pArray,
                                                      CMilSlaveHandleTable *pTable)
{
    HRESULT hr = S_OK;
    if (!*pHandle)
        return hr;

    CMilSlaveResource *pResource = pTable->GetResource(*pHandle, type);
    if (!pResource)
    {
        hr = E_HANDLE;
        DoStackCapture(hr, 275);
        return hr;
    }

    hr = RegisterNotifier(pResource);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 279);
        return hr;
    }

    // DynArray::Add, inlined with its own lines.
    UINT cNew = pArray->GetCount() + 1;
    if (cNew < pArray->GetCount())
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 176);
    }
    else if (cNew > pArray->GetCapacity())
    {
        hr = pArray->AddMultipleAndSet(&pResource, 1);
        if (FAILED(hr))
            DoStackCapture(hr, 187);
    }
    else
    {
        (*pArray)[pArray->GetCount()] = pResource;
        pArray->SetCount(cNew);
    }

    if (FAILED(hr))
    {
        DoStackCapture(hr, 285);
        UnRegisterNotifierInternal(pResource);
    }
    else
    {
        *pHandle = pArray->GetCount() - 1;
    }
    return hr;
}

// 0x7FF4E0DF144 UnmarshalResourceArray
// Reads cbArray / 4 handles from the payload into a new array of their resources (GpFree'd by the caller), and moves
// the cursor past them. Handle 0 is a NULL entry when fAllowNull, else E_HANDLE.
HRESULT UnmarshalResourceArray(const BYTE *&pbData, UINT &cbData, UINT cbArray, MIL_RESOURCE_TYPE type,
                               __int64 unused, UINT &cResources, CMilSlaveResource **&ppResources,
                               CMilSlaveHandleTable *pTable, bool fAllowNull, MIL_RESOURCE_TYPE type2)
{
    UNREFERENCED_PARAMETER(unused);
    HRESULT hr = S_OK;
    cResources = 0;
    ppResources = nullptr;

    if (cbArray > cbData || (cbArray & 3))
        IFCFAIL(UCEERR_MALFORMEDPACKET, 83);

    {
        UINT c = cbArray / 4;
        cResources = c;
        if (c)
        {
            IFC(WPF::HrMalloc(0, sizeof(CMilSlaveResource *), c, &ppResources), 106);

            const BYTE *pb = pbData;
            for (UINT i = 0; i < c; i++)
            {
                UINT h = *reinterpret_cast<const UINT *>(pb);
                pb += sizeof(UINT);
                CMilSlaveResource *pResource = nullptr;
                if (h)
                {
                    pResource = pTable->GetResource(h, type);
                    if (!pResource && type2 != TYPE_NULL)
                        pResource = pTable->GetResource(h, type2);
                    if (!pResource)
                        IFCFAIL(E_HANDLE, 130);
                }
                else if (!fAllowNull)
                {
                    IFCFAIL(E_HANDLE, 134);
                }
                ppResources[i] = pResource;
            }

            // The checked pointer and size arithmetic of the original (it cannot fail here).
            SIZE_T cbRead = static_cast<SIZE_T>(pb - pbData);
            if (cbData < cbRead)
                IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 155);
            cbData = static_cast<UINT>(cbData - cbRead);
            pbData = pb;
        }
    }

Cleanup:
    if (FAILED(hr))
    {
        if (ppResources)
        {
            WPF::g_pProcessHeap->Free(ppResources);
            ppResources = nullptr;
        }
        cResources = 0;
    }
    return hr;
}

// 0x7FF4E11C0DC GetRectangleCurrentValue
// The rect value (or *pDefault) in floats.
HRESULT GetRectangleCurrentValue(const MilPointAndSizeD *pDefault, CMilSlaveResource *pResource,
                                 MilPointAndSizeF *pOut)
{
    MilPointAndSizeD rect;
    HRESULT hr = GetRectCurrentValue(pDefault, pResource, &rect);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 206);
    }
    else
    {
        pOut->X = static_cast<float>(rect.X);
        pOut->Y = static_cast<float>(rect.Y);
        pOut->Width = static_cast<float>(rect.Width);
        pOut->Height = static_cast<float>(rect.Height);
    }
    return hr;
}
