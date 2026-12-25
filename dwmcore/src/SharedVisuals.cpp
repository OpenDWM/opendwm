// OpenDWM: the DWM's visuals shown inside applications' DirectComposition trees (SharedVisuals.h; docs/dcomp-plan.md D5a).

#include "SharedVisuals.h"

#include "CMilVisual.h"
#include "DynArray.h"
#include "platform/DCompDecoder.h"
#include "platform/DCompTargets.h"
#include "platform/Log.h"

namespace
{
struct Attachment
{
    CMilVisual *pVisual;        // the DWM's visual; referenced
    UINT channel, handle;       // the shared visual, by the decoder's names (its kernel channel and handle there)
    CMilVisual *pHost;          // the decoder's shared visual once made, referenced; nullptr while it is not
};

DynArray<Attachment> s_attachments;

UINT Id(const CMilVisual *pVisual)
{
    return static_cast<UINT>(reinterpret_cast<UINT_PTR>(pVisual));
}

// Ours out of its shared visual, which it no longer holds.
void Unhook(Attachment &attachment)
{
    if (!attachment.pHost)
        return;
    if (attachment.pVisual->GetParent() == attachment.pHost)
        attachment.pHost->RemoveChildAndInvalidate(attachment.pVisual);
    attachment.pHost->Release();
    attachment.pHost = nullptr;
}

void Remove(UINT i)
{
    Attachment attachment = s_attachments[i];
    s_attachments.RemoveAt(i);
    Unhook(attachment);
    attachment.pVisual->Release();
}

enum Outcome
{
    Pending,        // the decoder has not made the shared visual yet
    Attached,
    Dropped,        // it could not go there: the attachment is gone
};

const wchar_t *Name(Outcome outcome)
{
    return outcome == Attached ? L"attached" : outcome == Pending ? L"pending" : L"dropped";
}

// The attachment i under its shared visual, if the decoder has made it: on top of its children, as 10240's udwm inserts
// the thumbnail (InsertRelative without a reference).
Outcome Resolve(UINT i)
{
    Attachment &attachment = s_attachments[i];
    CMilVisual *pHost = DCompDecoder::FindVisual(attachment.channel, attachment.handle);
    if (!pHost)
        return Pending;
    CMilVisual *pVisual = attachment.pVisual;
    bool fCycle = false;
    for (CMilVisual *p = pHost; p && !fCycle; p = p->GetParent())
        fCycle = p == pVisual;
    HRESULT hr = E_INVALIDARG;
    if (!fCycle)
    {
        hr = S_OK;
        if (pVisual->GetParent())
            hr = pVisual->GetParent()->RemoveChildAndInvalidate(pVisual);
        if (SUCCEEDED(hr))
            hr = pHost->InsertChildAt(pVisual, pHost->GetChildrenCount());
    }
    if (FAILED(hr))
    {
        PlatformLog::Write(L"shared visuals: %08X under kernel channel %u handle %u failed 0x%08X", Id(pVisual),
                           attachment.channel, attachment.handle, static_cast<UINT>(hr));
        Remove(i);
        return Dropped;
    }
    CMilVisual::PropagateFlags(pHost, TRUE, FALSE, FALSE);
    CMilVisual::PropagateFlags(pVisual, FALSE, TRUE, FALSE);
    pHost->AddRef();
    attachment.pHost = pHost;
    return Attached;
}
}

void SharedVisuals::Attach(CMilVisual *pVisual, HANDLE hShared)
{
    Detach(pVisual);
    UINT channel = 0, handle = 0;
    const bool fReferenced = DCompTargets::Reference(hShared, &channel, &handle);
    if (hShared)
        CloseHandle(hShared);
    if (!fReferenced || !channel)
    {
        PlatformLog::Write(L"shared visuals: %08X: %s", Id(pVisual), fReferenced ? L"dropped" : L"not referenced");
        return;
    }
    const Attachment attachment = {pVisual, channel, handle, nullptr};
    if (FAILED(s_attachments.Add(attachment)))
        return;
    pVisual->AddRef();
    const Outcome outcome = Resolve(s_attachments.GetCount() - 1);
    CMilVisual *pHost = DCompDecoder::FindVisual(channel, handle);
    PlatformLog::Write(L"shared visuals: %08X under kernel channel %u handle %u: %s (%08X, %s)", Id(pVisual), channel,
                       handle, Name(outcome), Id(pHost), pHost && pHost->GetParent() ? L"in a tree" : L"no parent");
}

void SharedVisuals::Detach(CMilVisual *pVisual)
{
    for (UINT i = 0; i < s_attachments.GetCount(); ++i)
    {
        if (s_attachments[i].pVisual == pVisual)
        {
            Remove(i);
            return;
        }
    }
}

// Every attachment follows the visual the decoder has at its kernel channel and handle now. One that was attached at
// once may have gone under a stale visual: the kernel gives a deleted visual's handle to the next shared visual, and
// win32k's message about the new one (0x40000050) can reach the DWM before the kernel frame that deletes the old one and
// makes the new one (Alt+Tab, which makes and drops its thumbnails each time it opens). So a visual the decoder no longer
// has leaves its attachment pending, and one that took its handle takes the attachment.
void SharedVisuals::ResolvePending()
{
    for (UINT i = s_attachments.GetCount(); i-- > 0;)
    {
        Attachment &attachment = s_attachments[i];
        const UINT id = Id(attachment.pVisual);
        if (attachment.pHost)
        {
            if (DCompDecoder::FindVisual(attachment.channel, attachment.handle) == attachment.pHost)
                continue;
            Unhook(attachment);
            PlatformLog::Write(L"shared visuals: %08X: kernel channel %u handle %u is no longer its shared visual", id,
                               attachment.channel, attachment.handle);
        }
        const Outcome outcome = Resolve(i);
        if (outcome != Pending)
            PlatformLog::Write(L"shared visuals: %08X %s", id, Name(outcome));
    }
}

void SharedVisuals::Dump()
{
    PlatformLog::Write(L"dump: %u shared visuals", s_attachments.GetCount());
    for (UINT i = 0; i < s_attachments.GetCount(); ++i)
    {
        const Attachment &attachment = s_attachments[i];
        PlatformLog::Write(L"dump: shared: ours %08X (parent %08X) for kernel channel %u handle %u: host %08X, there now %08X",
                           Id(attachment.pVisual), Id(attachment.pVisual->GetParent()), attachment.channel,
                           attachment.handle, Id(attachment.pHost),
                           Id(DCompDecoder::FindVisual(attachment.channel, attachment.handle)));
        UINT depth = 0;
        for (CMilVisual *p = attachment.pHost ? attachment.pHost->GetParent() : nullptr; p && depth < 24;
             p = p->GetParent(), ++depth)
            PlatformLog::Write(L"dump:   up %08X, %u children", Id(p), static_cast<UINT>(p->m_children.GetCount()));
    }
}

UINT SharedVisuals::Count()
{
    return s_attachments.GetCount();
}

UINT SharedVisuals::PendingCount()
{
    UINT c = 0;
    for (UINT i = 0; i < s_attachments.GetCount(); ++i)
        c += s_attachments[i].pHost ? 0 : 1;
    return c;
}

void SharedVisuals::Reset()
{
    while (s_attachments.GetCount())
        Remove(s_attachments.GetCount() - 1);
}
